//
//  __lsta.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 2/4/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include <__lsta.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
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

#define MIN_GROSS_BLOCK_SIZE    (sizeof(block_header_t) + sizeof(word_t) + sizeof(block_trailer_t))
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


// A memory region manages a contiguous range of memory.
typedef struct mem_region {
    struct mem_region* _Nullable    next;
    char* _Nonnull                  lower;  // Lowest address from which to allocate (word aligned)
    char* _Nonnull                  upper;  // Address just beyond the last allocatable address (word aligned)
    lsta_error_func_t _Nonnull      error_func;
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
static bool mem_region_manages(const mem_region_t* _Nonnull mr, char* _Nullable addr)
{
    return (addr >= mr->lower && addr < mr->upper) ? true : false;
}

// Returns the trailer of the block with the header 'bhdr'. Returns NULL if the
// header or trailer is corrupted or the block extends past the end of the region.
static block_trailer_t* _Nullable mem_region_trailer(const mem_region_t* _Nonnull mr, block_header_t* _Nonnull bhdr)
{
    if (!__validate_block_header(bhdr) || bhdr->size == 0) {
        return NULL;
    }

    const word_t gross_size = __abs(bhdr->size);
    if (gross_size < MIN_GROSS_BLOCK_SIZE || gross_size > (mr->upper - (char*)bhdr)) {
        return NULL;
    }

    block_trailer_t* btrl = (block_trailer_t*)((char*)bhdr + gross_size - sizeof(block_trailer_t));
    if (!__validate_block_trailer(btrl) || btrl->size != bhdr->size) {
        return NULL;
    }

    return btrl;
}

// Returns the header of the block in front of the block with the header 'bhdr'.
// '*pOutPredHdr' is set to NULL if 'bhdr' is the first block in the region.
// Returns false if the predecessor block is corrupted.
static bool mem_region_pred(const mem_region_t* _Nonnull mr, block_header_t* _Nonnull bhdr, block_header_t* _Nullable * _Nonnull pOutPredHdr)
{
    *pOutPredHdr = NULL;

    if ((char*)bhdr <= mr->lower) {
        // First block in the region. The memory in front of it is the mem_region_t
        return true;
    }

    block_trailer_t* pred_trl = (block_trailer_t*)((char*)bhdr - sizeof(block_trailer_t));
    if (!__validate_block_trailer(pred_trl) || pred_trl->size == 0) {
        return false;
    }

    const word_t gross_pred_size = __abs(pred_trl->size);
    if (gross_pred_size > ((char*)bhdr - mr->lower)) {
        return false;
    }

    block_header_t* pred_hdr = (block_header_t*)((char*)bhdr - gross_pred_size);
    if (mem_region_trailer(mr, pred_hdr) != pred_trl) {
        return false;
    }

    *pOutPredHdr = pred_hdr;
    return true;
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

// Allocates 'nbytes' from the given memory region.
static void* _Nullable mem_region_alloc(mem_region_t* _Nonnull mr, size_t nbytes)
{
    if (nbytes > MAX_NET_BLOCK_SIZE) {
        return NULL;
    }

    // Find a suitable free block.
    const word_t gross_nbytes = sizeof(block_header_t) + __Ceil_PowerOf2(nbytes, WORD_SIZE) + sizeof(block_trailer_t);
    char* p = mr->lower;
    bool success = false;

    while (p < mr->upper) {
        if (((block_header_t*)p)->size >= gross_nbytes) {
            success = true;
            break;
        }

        p += __abs(((block_header_t*)p)->size);
    }
    if (!success) {
        return NULL;
    }
    

    // We found a suitable free block. Split the front portion off for our new
    // allocated block. However, the remainder of the free block might not be
    // big enough to hold a new free block. We simply turn the whole free block
    // into the allocated block in this case.
    const word_t gross_fsize = ((block_header_t*)p)->size - gross_nbytes;

    if (gross_fsize >= MIN_GROSS_BLOCK_SIZE) {
        block_header_t* bhdr = (block_header_t*)p;
        block_trailer_t* btrl = (block_trailer_t*)(p + gross_nbytes - sizeof(block_trailer_t));
        block_header_t* fhdr = (block_header_t*)(p + gross_nbytes);
        block_trailer_t* ftrl = (block_trailer_t*)(p + ((block_header_t*)p)->size - sizeof(block_trailer_t));

        bhdr->size = -gross_nbytes;
        bhdr->pat = HEADER_PATTERN;
        btrl->size = -gross_nbytes;
        btrl->pat = TRAILER_PATTERN;

        fhdr->size = gross_fsize;
        fhdr->pat = HEADER_PATTERN;
        ftrl->size = gross_fsize;
        ftrl->pat = TRAILER_PATTERN;

        return ((char*)bhdr) + sizeof(block_header_t);
    }
    else {
        // Turn the whole free block into our allocated block
        block_header_t* bhdr = (block_header_t*)p;
        block_trailer_t* btrl = (block_trailer_t*)(p + bhdr->size - sizeof(block_trailer_t));

        bhdr->size = -bhdr->size;
        bhdr->pat = HEADER_PATTERN;
        btrl->size = -btrl->size;
        btrl->pat = TRAILER_PATTERN;

        return ((char*)bhdr) + sizeof(block_header_t);
    }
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
    const word_t gross_new_size = sizeof(block_header_t) + __Ceil_PowerOf2(new_size, WORD_SIZE) + sizeof(block_trailer_t);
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
    char* p = ptr;

    // Calculate the 'ptr' block header, trailer & gross block size
    block_header_t* bhdr = (block_header_t*)(p - sizeof(block_header_t));
    if (!__validate_block_header(bhdr)) {
        goto corruption;
    }

    if (bhdr->size >= 0) {
        mem_region_error(mr, MERR_DOUBLE_FREE, "free", p);
        return false;
    }
    
    block_trailer_t* btrl = mem_region_trailer(mr, bhdr);
    if (btrl == NULL) {
        goto corruption;
    }


    // Get the block in front of 'ptr' and the block following 'ptr'. They may be
    // freed or allocated. The first block in the region has no predecessor and
    // the last block in the region has no successor.
    block_header_t* pred_hdr;
    block_header_t* succ_hdr;
    if (!mem_region_pred(mr, bhdr, &pred_hdr) || !mem_region_succ(mr, btrl, &succ_hdr)) {
        goto corruption;
    }

    block_trailer_t* pred_trl = (block_trailer_t*)((char*)bhdr - sizeof(block_trailer_t));
    block_trailer_t* succ_trl = (succ_hdr) ? (block_trailer_t*)((char*)succ_hdr + __abs(succ_hdr->size) - sizeof(block_trailer_t)) : NULL;


    // Figure out the memory configuration:
    // 0x00 -> pred & succ are allocated or don't exist
    // 0x01 -> pred allocated or doesn't exist; succ freed
    // 0x10 -> pred freed; succ allocated or doesn't exist
    // 0x11 -> pred & succ freed
    unsigned int config = 0;
    if (succ_hdr && succ_hdr->size > 0) {
        config |= 0x01;
    }
    if (pred_hdr && pred_hdr->size > 0) {
        config |= 0x10;
    }

    switch (config) {
        case 0x00:
            // Pred & succ are allocated. Just mark the block as free
            bhdr->size = -bhdr->size;
            btrl->size = -btrl->size;
            break;

        case 0x01:
            // Successor is free
            bhdr->size = ((char*)succ_trl) - ((char*)bhdr) + sizeof(block_trailer_t);
            btrl->pat = 0;
            succ_hdr->pat = 0;
            succ_trl->size = bhdr->size;
            break;

        case 0x10:
            // Predecessor is free
            pred_hdr->size = ((char*)btrl) - ((char*)pred_hdr) + sizeof(block_trailer_t);
            pred_trl->pat = 0;
            bhdr->pat = 0;
            btrl->size = pred_hdr->size;
            break;

        case 0x11:
            // Pred & succ are free
            pred_hdr->size = ((char*)succ_trl) - ((char*)pred_hdr) + sizeof(block_trailer_t);
            pred_trl->pat = 0;
            bhdr->pat = 0;
            btrl->pat = 0;
            succ_hdr->pat = 0;
            succ_trl->size = pred_hdr->size;
            break;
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
        self = mem_region_alloc(mr, sizeof(struct lsta));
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
static mem_region_t* _Nullable __lsta_getmemregion(lsta_t _Nonnull self, void* _Nullable addr)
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
errno_t __lsta_add_memregion(lsta_t _Nonnull self, const mem_desc_t* _Nonnull md)
{
    if (md->lower == NULL || md->upper == md->lower) {
        return EINVAL;
    }

    mem_region_t* mr = mem_region_create(md, self->error_func);
    if (mr) {
        self->last_region->next = mr;
        self->last_region = mr;
        return EOK;
    }
    return ENOMEM;
}

static errno_t __lsta_trygrowstore(lsta_t _Nonnull self, size_t minByteCount)
{
    if (self->grow_func && self->grow_func(self, minByteCount)) {
        return EOK;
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
    void* ptr = NULL;
    mem_region_t* mr = self->first_region;

    while (mr) {
        ptr = mem_region_alloc(mr, nbytes);
        if (ptr != NULL) {
            break;
        }

        mr = mr->next;
    }


    // Try expanding the backing store if we've exhausted our existing memory regions
    if (ptr == NULL) {
        if (__lsta_trygrowstore(self, MEM_REGION_SIZE_FOR(nbytes)) == EOK) {
            ptr = mem_region_alloc(self->last_region, nbytes);
        }
    }

    return ptr;
}

// Attempts to deallocate the given memory block. Returns EOK on success and
// ENOTBLK if the allocator does not manage the given memory block.
errno_t __lsta_dealloc(lsta_t _Nonnull self, void* _Nullable ptr)
{
    if (ptr == NULL || ((uintptr_t) ptr) == UINTPTR_MAX) {
        return EOK;
    }
    
    // Find out which memory region contains the block that we want to free
    mem_region_t* mr = __lsta_getmemregion(self, ptr);
    if (mr == NULL) {
        // 'ptr' isn't managed by this allocator
        return ENOTBLK;
    }


    // Tell the memory region to free the memory block
    mem_region_free(mr, ptr);
    
    return EOK;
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
errno_t __lsta_getblocksize(lsta_t _Nonnull self, void* _Nullable ptr, size_t* _Nonnull pOutSize)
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

    return EOK;
}
