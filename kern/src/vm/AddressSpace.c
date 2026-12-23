// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "AddressSpace.h"
#include <hal/cpu.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>


typedef struct MemEntry {
    char* _Nullable mem;
    size_t          size;
} MemEntry;

#define MEM_BLOCKS_CAPACITY 8
typedef struct MemBlocks {
    queue_node_t    node;
    size_t          count;  // Number of entries in use
    MemEntry        blocks[MEM_BLOCKS_CAPACITY];
} MemBlocks;


void AddressSpace_Init(AddressSpaceRef _Nonnull self)
{
    self->mblocks = QUEUE_INIT;
    self->virt_size = 0;
    mtx_init(&self->mtx);
}

void AddressSpace_Deinit(AddressSpaceRef _Nonnull self)
{
    AddressSpace_UnmapAll(self);
    mtx_deinit(&self->mtx);
}

size_t AddressSpace_GetVirtualSize(AddressSpaceRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t vsize = self->virt_size;
    mtx_unlock(&self->mtx);

    return vsize;
}

// Allocates more address space to the calling process. The address space is
// expanded by 'nbytes' bytes. A pointer to the first byte in the newly allocated
// address space portion is return in 'pOutMem'. 'pOutMem' is set to NULL and a
// suitable error is returned if the allocation failed. 'nbytes' must be greater
// than 0 and a multiple of the CPU page size.
errno_t AddressSpace_Allocate(AddressSpaceRef _Nonnull self, size_t nbytes, void* _Nullable * _Nonnull pOutMem)
{
    decl_try_err();
    MemBlocks* bp = NULL;
    char* p = NULL;

    if (nbytes == 0) {
        return EINVAL;
    }
    if (__Floor_PowerOf2(nbytes, CPU_PAGE_SIZE) != nbytes) {
        return EINVAL;
    }


    mtx_lock(&self->mtx);

    // Allocate the memory block
    try(kalloc(nbytes, (void**) &p));


    // Get a free entry. Only the last MemBlocks may have free entries and there
    // is never an empty MemBlocks in the list. AddressSpace_Free() relies on this.
    bp = (MemBlocks*)self->mblocks.last;
    if (bp == NULL || bp->count == MEM_BLOCKS_CAPACITY) {
        try(kalloc_cleared(sizeof(MemBlocks), (void**) &bp));
        bp->node = QUEUE_NODE_INIT;
        queue_add_last(&self->mblocks, &bp->node);
    }


    // Add the memory block to our list
    bp->blocks[bp->count].mem = p;
    bp->blocks[bp->count].size = nbytes;
    bp->count++;
    self->virt_size += nbytes;

catch:
    mtx_unlock(&self->mtx);

    if (err != EOK) {
        kfree(p);
        p = NULL;
    }

    *pOutMem = p;
    return err;
}

errno_t AddressSpace_Free(AddressSpaceRef _Nonnull self, void* _Nonnull mem)
{
    decl_try_err();
    MemBlocks* bp;
    MemBlocks* prev_bp = NULL;
    MemEntry* ep = NULL;

    mtx_lock(&self->mtx);

    // Find the entry of the memory block. Go all the way to the last MemBlocks
    // because we need it and its predecessor below
    bp = (MemBlocks*)self->mblocks.first;
    while (bp) {
        for (size_t i = 0; ep == NULL && i < bp->count; i++) {
            if (bp->blocks[i].mem == mem) {
                ep = &bp->blocks[i];
            }
        }

        if (bp->node.next == NULL) {
            break;
        }
        prev_bp = bp;
        bp = (MemBlocks*)bp->node.next;
    }

    if (ep == NULL) {
        throw(EINVAL);
    }

    self->virt_size -= ep->size;
    kfree(ep->mem);


    // Move the very last entry to the entry that we've just freed. This way the
    // list doesn't have holes and it doesn't grow if blocks are allocated and
    // freed over and over again.
    bp->count--;
    *ep = bp->blocks[bp->count];
    bp->blocks[bp->count].mem = NULL;
    bp->blocks[bp->count].size = 0;

    if (bp->count == 0) {
        queue_remove(&self->mblocks, (prev_bp) ? &prev_bp->node : NULL, &bp->node);
        kfree(bp);
    }

catch:
    mtx_unlock(&self->mtx);

    return err;
}

static void _AddressSpace_UnmapAll(AddressSpaceRef _Nonnull _Locked self)
{
    MemBlocks* cp = (MemBlocks*)self->mblocks.first;

    while (cp) {
        MemBlocks* np = (MemBlocks*)cp->node.next;

        for (size_t i = 0; i < cp->count; i++) {
            kfree(cp->blocks[i].mem);
            cp->blocks[i].mem = NULL;
            cp->blocks[i].size = 0;
        }

        cp->node = QUEUE_NODE_INIT;
        kfree(cp);

        cp = np;
    }

    self->mblocks = QUEUE_INIT;
    self->virt_size = 0;
}

void AddressSpace_UnmapAll(AddressSpaceRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    _AddressSpace_UnmapAll(self);
    mtx_unlock(&self->mtx);
}

void AddressSpace_AdoptMappingsFrom(AddressSpaceRef _Nonnull self, AddressSpaceRef _Nonnull other)
{
    mtx_lock(&self->mtx);
    _AddressSpace_UnmapAll(self);

    self->mblocks = other->mblocks;
    self->virt_size = other->virt_size;

    other->mblocks = QUEUE_INIT;
    other->virt_size = 0;
    mtx_unlock(&self->mtx);
}

// Upper bound for the number of MemBlocks we look at. The list may be damaged
// if the kernel has crashed and we don't want to loop forever in this case.
#define MAX_MEM_BLOCKS_TO_SEARCH    512

bool AddressSpace_FindBlockUnlocked(AddressSpaceRef _Nonnull self, const void* _Nullable addr, char* _Nullable * _Nonnull pOutBase, size_t* _Nonnull pOutSize)
{
    const uintptr_t a = (uintptr_t)addr;
    const MemBlocks* bp = (const MemBlocks*)self->mblocks.first;

    for (int n = 0; bp && n < MAX_MEM_BLOCKS_TO_SEARCH; n++) {
        for (size_t i = 0; i < bp->count && i < MEM_BLOCKS_CAPACITY; i++) {
            const MemEntry* ep = &bp->blocks[i];

            if (ep->mem && a >= (uintptr_t)ep->mem && a - (uintptr_t)ep->mem < ep->size) {
                *pOutBase = ep->mem;
                *pOutSize = ep->size;
                return true;
            }
        }

        bp = (const MemBlocks*)bp->node.next;
    }

    return false;
}
