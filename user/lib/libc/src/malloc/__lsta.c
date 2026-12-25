// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include <__lsta.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <ext/bit.h>
#include <ext/math.h>


#if defined(__ILP32__)
typedef int32_t word_t;
#define WORD_SIZE   4
#define WORD_MAX    INT_MAX
// 'bhdr'
#define HEADER_PATTERN  ((word_t)0x62686472)
// 'btrl'
#define TRAILER_PATTERN ((word_t)0x6274726c)
#elif defined(__LLP64__) || defined(__LP64__)
typedef int64_t word_t;
#define WORD_SIZE   8
#define WORD_MAX    LLONG_MAX
// 'bhdr'
#define HEADER_PATTERN  ((word_t)0x6268647272646862)
// 'btrl'
#define TRAILER_PATTERN ((word_t)0x6274726c6c727462)
#else
#error "unknown data model"
#endif

// A block must be big enough to hold a free_block_t and a trailer once it's freed
#define MIN_GROSS_BLOCK_SIZE    ((word_t)(sizeof(free_block_t) + sizeof(block_trailer_t)))
#define MAX_NET_BLOCK_SIZE      (WORD_MAX - sizeof(block_header_t) - sizeof(block_trailer_t))


// A memory block (freed or allocated) has a header at the beginning (lowest address)
// and a trailer (highest address) at its end. The header and trailer store the
// block size. The size is the gross block size in terms of bytes. So it includes
// the size of the header and the trailer. The sign bit of the block size indicates
// whether the block is in allocated or freed state: sign bit set to 1 means
// allocated and sign bit set to 0 means freed.

typedef struct block_header {
    word_t  size;       // < 0 -> allocated block; > 0 -> free block; == 0 -> invalid; gross block size in bytes := |size|
    word_t  pat;        // HEADER_PATTERN
} block_header_t;

typedef struct block_trailer {
    word_t  pat;        // TRAILER_PATTERN
    word_t  size;       // < 0 -> allocated block; > 0 -> free block; == 0 -> invalid; gross block size in bytes := |size|
} block_trailer_t;

// A free block. The links are stored in the part of the block that belongs to the
// user while the block is allocated.
typedef struct free_block {
    block_header_t                  hdr;
    struct free_block* _Nullable    next;
    struct free_block** _Nonnull    pprev;  // The pointer that points to this block: 'next' of the previous block or the list head
} free_block_t;


// Every memory region keeps its free blocks in a number of lists. All blocks in a
// list are of a similar gross size. There is one list per size for the sizes
// below SMALL_BLOCK_LIMIT. Above that, every list covers a power of two:
// [64, 128), [128, 256), ... The last list holds all blocks that are even bigger.
#define FREE_LIST_COUNT         32
#define SMALL_BLOCK_LIMIT_LOG2  6
#define SMALL_BLOCK_LIMIT       ((word_t)1 << SMALL_BLOCK_LIMIT_LOG2)
#define SMALL_FREE_LIST_COUNT   ((int)((SMALL_BLOCK_LIMIT - MIN_GROSS_BLOCK_SIZE) / WORD_SIZE))

// The bit in 'free_mask' for the list with index 'i'. The lowest index is the most
// significant bit. So the number of leading zeros is the index of the first list
// that isn't empty.
#define FREE_LIST_BIT(__i)      (0x80000000ul >> (__i))


// A memory region manages a contiguous range of memory.
typedef struct mem_region {
    struct mem_region* _Nullable    next;
    char* _Nonnull                  lower;  // Lowest address from which to allocate (word aligned)
    char* _Nonnull                  upper;  // Address just beyond the last allocatable address (word aligned)
    lsta_error_func_t _Nonnull      error_func;
    uint32_t                        free_mask;                      // Bit is set if the corresponding free list isn't empty
    free_block_t* _Nullable         free_list[FREE_LIST_COUNT];
} mem_region_t;


// Size of a memory region that is big enough to allocate a block of 'nbytes'
// bytes: the region header, the block header and trailer, plus the worst case
// alignment adjustments of the region bounds and the block size.
#define MEM_REGION_SIZE_FOR(nbytes) \
(sizeof(mem_region_t) + sizeof(block_header_t) + __Ceil_PowerOf2(nbytes, WORD_SIZE) + sizeof(block_trailer_t) + 2*WORD_SIZE)


// An allocator manages memory from a pool of memory regions.
struct lsta {
    mem_region_t* _Nonnull      first_region;
    mem_region_t* _Nonnull      last_region;
    lsta_grow_func_t _Nullable  grow_func;
    lsta_error_func_t _Nonnull  error_func;
};


unsigned int    __g_lsta_debug;


// Returns the index of the free list for blocks of the given gross size.
static inline int free_list_index(word_t gross_size)
{
    if (gross_size < SMALL_BLOCK_LIMIT) {
        return (int)((gross_size - MIN_GROSS_BLOCK_SIZE) / WORD_SIZE);
    }

#if WORD_SIZE == 4
    const int log2_size = 31 - (int)leading_zeros_ul(gross_size);
#else
    const int log2_size = 63 - (int)leading_zeros_ull(gross_size);
#endif
    const int idx = SMALL_FREE_LIST_COUNT + log2_size - SMALL_BLOCK_LIMIT_LOG2;

    return __min(idx, FREE_LIST_COUNT - 1);
}

// Adds a free block to the free list that matches its size. The block size must
// already be set.
static inline void mem_region_link(mem_region_t* _Nonnull mr, block_header_t* _Nonnull bhdr)
{
    const int idx = free_list_index(bhdr->size);
    free_block_t* fb = (free_block_t*)bhdr;
    free_block_t* next = mr->free_list[idx];

    fb->next = next;
    fb->pprev = &mr->free_list[idx];
    if (next) {
        next->pprev = &fb->next;
    }
    mr->free_list[idx] = fb;
    mr->free_mask |= FREE_LIST_BIT(idx);
}

// Returns false if the links of the free block or of one of its neighbors in the
// free list were overwritten. This is usually the result of a write to memory
// that was already freed.
static inline bool mem_region_check_links(const block_header_t* _Nonnull bhdr)
{
    const free_block_t* fb = (const free_block_t*)bhdr;

    return *fb->pprev == fb && (fb->next == NULL || fb->next->pprev == &fb->next);
}

// Removes a free block from its free list.
static inline void mem_region_unlink(mem_region_t* _Nonnull mr, block_header_t* _Nonnull bhdr)
{
    free_block_t* fb = (free_block_t*)bhdr;

    *fb->pprev = fb->next;
    if (fb->next) {
        fb->next->pprev = fb->pprev;
    }
    else if (fb->pprev < &mr->free_list[FREE_LIST_COUNT]) {
        // This was the only block in the list. Note that the list heads are at a
        // lower address than all blocks of the region
        mr->free_mask &= ~FREE_LIST_BIT(fb->pprev - mr->free_list);
    }
}

// Replaces the free block 'bhdr' with the free block 'new_bhdr'. Both blocks must
// belong to the same free list.
static inline void mem_region_relink(block_header_t* _Nonnull bhdr, block_header_t* _Nonnull new_bhdr)
{
    free_block_t* next = ((free_block_t*)bhdr)->next;
    free_block_t** pprev = ((free_block_t*)bhdr)->pprev;
    free_block_t* new_fb = (free_block_t*)new_bhdr;

    new_fb->next = next;
    new_fb->pprev = pprev;
    *pprev = new_fb;
    if (next) {
        next->pprev = &new_fb->next;
    }
}

// Returns true if a block belongs to the same free list after it has grown from
// 'old_size' to 'new_size'. May return false although the list is the same.
static inline bool is_same_free_list(word_t old_size, word_t new_size)
{
    // A list covers a power of two: the most significant bit must not change
    return old_size >= SMALL_BLOCK_LIMIT && (new_size ^ old_size) < old_size;
}

// Initializes a new mem region structure in the given memory region. Assumes
// that the memory region structure is placed at the very bottom of the region
// and that all memory following the memory region header up to the top of the
// region should be allocatable.
// \param md the memory descriptor describing the memory region to manage
// \return pointer to the mem_region object
static mem_region_t* mem_region_create(const mem_desc_t* _Nonnull md, lsta_error_func_t _Nonnull errFunc)
{
    char* bptr = __Ceil_Ptr_PowerOf2(md->lower, WORD_SIZE);
    char* tptr = __Floor_Ptr_PowerOf2(md->upper, WORD_SIZE);

    if (tptr < bptr) {
        return NULL;
    }
    if ((tptr - bptr) < sizeof(mem_region_t)) {
        return NULL;
    }


    // Places the memory region header at the very bottom of the memory region
    mem_region_t* mr = (mem_region_t*)bptr;
    mr->next = NULL;
    mr->lower = __Ceil_Ptr_PowerOf2(bptr + sizeof(mem_region_t), WORD_SIZE);
    mr->upper = tptr;
    mr->error_func = errFunc;
    mr->free_mask = 0;
    memset(mr->free_list, 0, sizeof(mr->free_list));

    if ((mr->upper - mr->lower) < MIN_GROSS_BLOCK_SIZE) {
        return NULL;
    }


    // Cover all the rest in the memory region with a single freed block
    block_header_t* bhdr = (block_header_t*)mr->lower;
    bhdr->size = mr->upper - mr->lower;
    bhdr->pat = HEADER_PATTERN;

    block_trailer_t* btrl = (block_trailer_t*)(mr->upper - sizeof(block_trailer_t));
    btrl->size = mr->upper - mr->lower;
    btrl->pat = TRAILER_PATTERN;

    mem_region_link(mr, bhdr);

    return mr;
}

#define __validate_block_header(__bhdr) \
((__bhdr)->pat == HEADER_PATTERN)

#define __validate_block_trailer(__btrl) \
((__btrl)->pat == TRAILER_PATTERN)

static void mem_region_error(mem_region_t* _Nonnull self, int err, const char* _Nonnull funcName, void* _Nullable ptr)
{
    self->error_func(err, funcName, ptr);
}

// Returns true if the given memory address is managed by this memory region
// and false otherwise.
static inline bool mem_region_manages(const mem_region_t* _Nonnull mr, char* _Nullable addr)
{
    return (addr >= mr->lower && addr < mr->upper) ? true : false;
}

// Returns the trailer of the block with the header 'bhdr'. Returns NULL if the
// header or trailer is corrupted or the block extends past the end of the region.
static inline block_trailer_t* _Nullable mem_region_trailer(const mem_region_t* _Nonnull mr, block_header_t* _Nonnull bhdr)
{
    const word_t size = bhdr->size;
    const word_t gross_size = __abs(size);

    if (!__validate_block_header(bhdr) || gross_size < MIN_GROSS_BLOCK_SIZE || gross_size > (mr->upper - (char*)bhdr)) {
        return NULL;
    }

    block_trailer_t* btrl = (block_trailer_t*)((char*)bhdr + gross_size - sizeof(block_trailer_t));
    if (!__validate_block_trailer(btrl) || btrl->size != size) {
        return NULL;
    }

    return btrl;
}

// Returns the header of the block following the block with the trailer 'btrl'.
// '*pOutSuccHdr' is set to NULL if 'btrl' belongs to the last block in the region.
// Returns false if the successor block is corrupted.
static bool mem_region_succ(const mem_region_t* _Nonnull mr, block_trailer_t* _Nonnull btrl, block_header_t* _Nullable * _Nonnull pOutSuccHdr)
{
    char* p = (char*)btrl + sizeof(block_trailer_t);

    *pOutSuccHdr = NULL;

    if (p >= mr->upper) {
        // Last block in the region. The memory following it isn't ours
        return true;
    }

    if (mem_region_trailer(mr, (block_header_t*)p) == NULL) {
        return false;
    }

    *pOutSuccHdr = (block_header_t*)p;
    return true;
}

// Returns the size of the given memory block. This is the size minus the block
// header and plus whatever additional memory the allocator added based on its
// internal alignment constraints.
static size_t mem_region_block_size(mem_region_t* _Nonnull mr, void* _Nonnull ptr)
{
    char* p = ptr;
    block_header_t* bhdr = (block_header_t*)(p - sizeof(block_header_t));

    if (__validate_block_header(bhdr)) {
        return __abs(bhdr->size) - sizeof(block_header_t) - sizeof(block_trailer_t);
    }
    else {
        mem_region_error(mr, MERR_CORRUPTION, "size", p);
        return 0;
    }
}

// Returns the gross size of a block that can hold 'nbytes'. 'nbytes' must not be
// bigger than MAX_NET_BLOCK_SIZE.
static inline word_t gross_block_size(size_t nbytes)
{
    const word_t gross_size = sizeof(block_header_t) + __Ceil_PowerOf2(nbytes, WORD_SIZE) + sizeof(block_trailer_t);

    return __max(gross_size, MIN_GROSS_BLOCK_SIZE);
}

// Allocates a block with a gross size of at least 'gross_nbytes' from the given
// memory region. 'idx' is the index of the free list for 'gross_nbytes'.
static void* _Nullable mem_region_alloc(mem_region_t* _Nonnull mr, word_t gross_nbytes, int idx)
{
    block_header_t* bhdr = NULL;

    // The blocks in the list 'idx' may be too small. Take the first one that fits.
    if ((mr->free_mask & FREE_LIST_BIT(idx)) != 0) {
        free_block_t* fb = mr->free_list[idx];

        while (fb && fb->hdr.size < gross_nbytes) {
            fb = fb->next;
        }
        bhdr = (block_header_t*)fb;
    }

    // All blocks in the lists above 'idx' are big enough. Take the first block of
    // the first list that isn't empty.
    if (bhdr == NULL) {
        const uint32_t mask = mr->free_mask & (FREE_LIST_BIT(idx) - 1);

        if (mask == 0) {
            return NULL;
        }
        idx = (int)leading_zeros_ul(mask);
        bhdr = (block_header_t*)mr->free_list[idx];
    }


    const word_t gross_bsize = bhdr->size;
    block_trailer_t* btrl = (block_trailer_t*)((char*)bhdr + gross_bsize - sizeof(block_trailer_t));
    if (!__validate_block_header(bhdr) || gross_bsize < gross_nbytes || btrl->size != gross_bsize || !mem_region_check_links(bhdr)) {
        mem_region_error(mr, MERR_CORRUPTION, "alloc", (char*)bhdr + sizeof(block_header_t));
        return NULL;
    }


    // We found a suitable free block. Split the front portion off for our new
    // allocated block. However, the remainder of the free block might not be
    // big enough to hold a new free block. We simply turn the whole free block
    // into the allocated block in this case.
    const word_t gross_fsize = gross_bsize - gross_nbytes;

    if (gross_fsize >= MIN_GROSS_BLOCK_SIZE) {
        block_header_t* fhdr = (block_header_t*)((char*)bhdr + gross_nbytes);

        fhdr->size = gross_fsize;
        fhdr->pat = HEADER_PATTERN;
        btrl->size = gross_fsize;

        if (idx >= SMALL_FREE_LIST_COUNT && gross_fsize >= (SMALL_BLOCK_LIMIT << (idx - SMALL_FREE_LIST_COUNT))) {
            // The remainder is big enough to stay in the same list. This is what
            // happens most of the time
            mem_region_relink(bhdr, fhdr);
        }
        else {
            mem_region_unlink(mr, bhdr);
            mem_region_link(mr, fhdr);
        }

        btrl = (block_trailer_t*)((char*)fhdr - sizeof(block_trailer_t));
        btrl->pat = TRAILER_PATTERN;
    }
    else {
        // Turn the whole free block into our allocated block
        mem_region_unlink(mr, bhdr);
        gross_nbytes = gross_bsize;
    }

    bhdr->size = -gross_nbytes;
    btrl->size = -gross_nbytes;

    return ((char*)bhdr) + sizeof(block_header_t);
}

// Attempts to change the size of the given memory block to 'new_size' bytes in
// place. A block that is already big enough is left unchanged. A block that is
// too small is expanded into a free block that directly follows it. Returns true
// on success and false on failure.
static bool mem_region_grow_block(mem_region_t* _Nonnull mr, void* _Nonnull ptr, size_t new_size)
{    
    if (new_size > MAX_NET_BLOCK_SIZE) {
        return false;
    }


    // Calculate the 'ptr' block header, trailer & gross block size
    char* p = ptr;
    block_header_t* bhdr = (block_header_t*)(p - sizeof(block_header_t));
    block_trailer_t* btrl = mem_region_trailer(mr, bhdr);
    if (btrl == NULL) {
        goto corruption;
    }

    if (bhdr->size >= 0) {
        // this block isn't allocated
        return false;
    }

    const word_t gross_bsize = __abs(bhdr->size);
    const word_t gross_new_size = gross_block_size(new_size);
    if (gross_new_size <= gross_bsize) {
        // The block is already big enough
        return true;
    }


    // Calculate the block header, trailer & gross block size of the block
    // following the 'ptr' block. Give up if there is none or it isn't free.
    block_header_t* succ_hdr;
    if (!mem_region_succ(mr, btrl, &succ_hdr)) {
        goto corruption;
    }
    if (succ_hdr == NULL || succ_hdr->size < 0) {
        return false;
    }

    const word_t gross_succ_size = succ_hdr->size;
    block_trailer_t* succ_trl = (block_trailer_t*)((char*)succ_hdr + gross_succ_size - sizeof(block_trailer_t));
    const word_t avail_gross_size = gross_bsize + gross_succ_size;
    if (avail_gross_size < gross_new_size) {
        // The free block isn't big enough
        return false;
    }


    // A free block follows the allocated block. Expand the allocated block by
    // suitably shrinking the freed block.
    const word_t gross_fsize = avail_gross_size - gross_new_size;

    if (!mem_region_check_links(succ_hdr)) {
        goto corruption;
    }
    mem_region_unlink(mr, succ_hdr);

    btrl->pat = 0;
    succ_hdr->pat = 0;

    if (gross_fsize >= MIN_GROSS_BLOCK_SIZE) {
        block_trailer_t* new_btrl = (block_trailer_t*)((char*)bhdr + gross_new_size - sizeof(block_trailer_t));
        block_header_t* new_fhdr = (block_header_t*)((char*)new_btrl + sizeof(block_trailer_t));

        bhdr->size = -gross_new_size;
        bhdr->pat = HEADER_PATTERN;
        new_btrl->size = -gross_new_size;
        new_btrl->pat = TRAILER_PATTERN;

        new_fhdr->size = gross_fsize;
        new_fhdr->pat = HEADER_PATTERN;
        succ_trl->size = gross_fsize;
        succ_trl->pat = TRAILER_PATTERN;
        mem_region_link(mr, new_fhdr);
    }
    else {
        // The allocated block swallows all of the successor free block
        bhdr->size = -avail_gross_size;
        bhdr->pat = HEADER_PATTERN;
        succ_trl->size = -avail_gross_size;
        succ_trl->pat = TRAILER_PATTERN;
    }

    return true;


corruption:
    mem_region_error(mr, MERR_CORRUPTION, "grow", ptr);
    return false;
}

// Deallocates the given memory block. Expects that the memory block is managed
// by the given mem region.
// \param mr the memory region header
// \param ptr pointer to the block of the memory to free
static bool mem_region_free(mem_region_t* _Nonnull mr, void* _Nonnull ptr)
{
    block_header_t* bhdr = (block_header_t*)((char*)ptr - sizeof(block_header_t));

    if (__validate_block_header(bhdr) && bhdr->size >= 0) {
        mem_region_error(mr, MERR_DOUBLE_FREE, "free", ptr);
        return false;
    }

    block_trailer_t* btrl = mem_region_trailer(mr, bhdr);
    if (btrl == NULL) {
        goto corruption;
    }


    // Check the block following 'ptr'. The last block in the region has no
    // successor. Only a free successor is of interest later on.
    block_header_t* succ_hdr = (block_header_t*)((char*)btrl + sizeof(block_trailer_t));
    block_trailer_t* succ_trl = NULL;
    if ((char*)succ_hdr < mr->upper) {
        succ_trl = mem_region_trailer(mr, succ_hdr);
        if (succ_trl == NULL) {
            goto corruption;
        }
        if (succ_hdr->size < 0) {
            succ_trl = NULL;
        }
        else if (!mem_region_check_links(succ_hdr)) {
            goto corruption;
        }
    }


    // Check the block in front of 'ptr'. The first block in the region has no
    // predecessor. Only a free predecessor is of interest later on.
    block_header_t* pred_hdr = NULL;
    block_trailer_t* pred_trl = (block_trailer_t*)((char*)bhdr - sizeof(block_trailer_t));
    if ((char*)bhdr > mr->lower) {
        const word_t pred_size = pred_trl->size;
        const word_t gross_pred_size = __abs(pred_size);

        if (!__validate_block_trailer(pred_trl) || gross_pred_size < MIN_GROSS_BLOCK_SIZE || gross_pred_size > ((char*)bhdr - mr->lower)) {
            goto corruption;
        }

        pred_hdr = (block_header_t*)((char*)bhdr - gross_pred_size);
        if (!__validate_block_header(pred_hdr) || pred_hdr->size != pred_size) {
            goto corruption;
        }
        if (pred_size < 0) {
            pred_hdr = NULL;
        }
        else if (!mem_region_check_links(pred_hdr)) {
            goto corruption;
        }
    }


    // Merge the block with its free neighbors. The patterns of the headers and
    // trailers that end up inside of the merged block are cleared so that a stale
    // pointer to one of the old blocks is detected. A neighbor stays in its free
    // list or it is replaced there with the merged block whenever possible.
    word_t gross_size = -bhdr->size;
    bool isLinked = false;

    if (succ_trl) {
        const word_t gross_succ_size = succ_hdr->size;

        gross_size += gross_succ_size;
        if (pred_hdr == NULL && is_same_free_list(gross_succ_size, gross_size)) {
            mem_region_relink(succ_hdr, bhdr);
            isLinked = true;
        }
        else {
            mem_region_unlink(mr, succ_hdr);
        }
        btrl->pat = 0;
        succ_hdr->pat = 0;
        btrl = succ_trl;
    }
    if (pred_hdr) {
        const word_t gross_pred_size = pred_hdr->size;

        gross_size += gross_pred_size;
        if (is_same_free_list(gross_pred_size, gross_size)) {
            isLinked = true;
        }
        else {
            mem_region_unlink(mr, pred_hdr);
        }
        pred_trl->pat = 0;
        bhdr->pat = 0;
        bhdr = pred_hdr;
    }

    bhdr->size = gross_size;
    btrl->size = gross_size;
    if (!isLinked) {
        mem_region_link(mr, bhdr);
    }

    return true;


corruption:
    mem_region_error(mr, MERR_CORRUPTION, "free", ptr);
    return false;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Allocator
// MARK: -
////////////////////////////////////////////////////////////////////////////////

// Allocates a new heap.
lsta_t _Nullable __lsta_create(const mem_desc_t* _Nonnull md, lsta_grow_func_t _Nullable growFunc, lsta_error_func_t _Nonnull errFunc)
{
    lsta_t self = NULL;
    mem_region_t* mr = mem_region_create(md, errFunc);

    if (mr) {
        const word_t gross_nbytes = gross_block_size(sizeof(struct lsta));

        self = mem_region_alloc(mr, gross_nbytes, free_list_index(gross_nbytes));
        if (self) {
            self->first_region = mr;
            self->last_region = mr;
            self->grow_func = growFunc;
            self->error_func = errFunc;
        }
    }

    return self;
}

// Returns the MemRegion managing the given address. NULL is returned if this
// allocator does not manage the given address.
static inline mem_region_t* _Nullable __lsta_getmemregion(lsta_t _Nonnull self, void* _Nullable addr)
{
    mem_region_t* mr = self->first_region;

    while (mr) {
        if (mem_region_manages(mr, addr)) {
            return mr;
        }

        mr = mr->next;
    }

    return NULL;
}

bool __lsta_isvalidptr(lsta_t _Nonnull self, void* _Nullable ptr)
{
    if (ptr == NULL || ((uintptr_t) ptr) == UINTPTR_MAX) {
        // Any allocator can take responsibility of that since deallocating these
        // things is a NOP anyway
        return true;
    }

    return __lsta_getmemregion(self, ptr) != NULL;
}

// Adds the given memory region to the allocator's available memory pool.
int __lsta_add_memregion(lsta_t _Nonnull self, const mem_desc_t* _Nonnull md)
{
    if (md->lower == NULL || md->upper == md->lower) {
        return EINVAL;
    }

    mem_region_t* mr = mem_region_create(md, self->error_func);
    if (mr) {
        self->last_region->next = mr;
        self->last_region = mr;
        return 0;
    }
    return ENOMEM;
}

static int __lsta_trygrowstore(lsta_t _Nonnull self, size_t minByteCount)
{
    if (self->grow_func && self->grow_func(self, minByteCount)) {
        return 0;
    }
    return ENOMEM;
}

void* _Nullable __lsta_alloc(lsta_t _Nonnull self, size_t nbytes)
{
    // A request for 0 bytes returns a minimum-size block. This way every call
    // returns a unique and suitably aligned pointer (C99 7.20.3)
    if (nbytes == 0) {
        nbytes = 1;
    }
    if (nbytes > MAX_NET_BLOCK_SIZE) {
        return NULL;
    }
    
    
    // Go through the available memory region trying to allocate the memory block
    // until it works.
    const word_t gross_nbytes = gross_block_size(nbytes);
    const int idx = free_list_index(gross_nbytes);
    void* ptr = NULL;
    mem_region_t* mr = self->first_region;

    while (mr) {
        ptr = mem_region_alloc(mr, gross_nbytes, idx);
        if (ptr != NULL) {
            break;
        }

        mr = mr->next;
    }


    // Try expanding the backing store if we've exhausted our existing memory regions
    if (ptr == NULL) {
        if (__lsta_trygrowstore(self, MEM_REGION_SIZE_FOR(nbytes)) == 0) {
            ptr = mem_region_alloc(self->last_region, gross_nbytes, idx);
        }
    }

    return ptr;
}

// Attempts to deallocate the given memory block. Returns 0 on success and
// ENOTBLK if the allocator does not manage the given memory block.
int __lsta_dealloc(lsta_t _Nonnull self, void* _Nullable ptr)
{
    if (ptr == NULL || ((uintptr_t) ptr) == UINTPTR_MAX) {
        return 0;
    }
    
    // Find out which memory region contains the block that we want to free
    mem_region_t* mr = __lsta_getmemregion(self, ptr);
    if (mr == NULL) {
        // 'ptr' isn't managed by this allocator
        return ENOTBLK;
    }


    // Tell the memory region to free the memory block
    mem_region_free(mr, ptr);
    
    return 0;
}

void* _Nullable __lsta_realloc(lsta_t _Nonnull self, void * _Nullable ptr, size_t new_size)
{
    if (ptr == NULL || ((uintptr_t) ptr) == UINTPTR_MAX) {
        return __lsta_alloc(self, new_size);
    }


    mem_region_t* mr = __lsta_getmemregion(self, ptr);
    if (mr == NULL) {
        // 'ptr' isn't managed by this allocator
        return NULL;
    }


    // Try resizing the block in place. This also handles shrinking and a
    // 'new_size' of 0 (the block is kept like a minimum-size block)
    if (mem_region_grow_block(mr, ptr, new_size)) {
        return ptr;
    }


    // No luck, allocate a new block of memory and copy the data over. The old
    // block is left untouched if the new block can not be allocated (C99 7.20.3.4)
    void* np = __lsta_alloc(self, new_size);
    if (np == NULL) {
        return NULL;
    }

    const size_t old_size = mem_region_block_size(mr, ptr);
    memcpy(np, ptr, __min(old_size, new_size));
    __lsta_dealloc(self, ptr);

    return np;
}

// Returns the size of the given memory block. This is the size minus the block
// header and plus whatever additional memory the allocator added based on its
// internal alignment constraints.
int __lsta_getblocksize(lsta_t _Nonnull self, void* _Nullable ptr, size_t* _Nonnull pOutSize)
{
    if (ptr == NULL || ((uintptr_t) ptr) == UINTPTR_MAX) {
        return 0;
    }


    // Make sure that we actually manage this memory block
    mem_region_t* mr = __lsta_getmemregion(self, ptr);
    if (mr == NULL) {
        // 'ptr' isn't managed by this allocator
        return ENOTBLK;
    }

    *pOutSize = mem_region_block_size(mr, ptr);

    return 0;
}
