//
//  BootAllocator.c
//  kernel
//
//  Created by Dietmar Planitzer on 8/12/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "BootAllocator.h"
#include <assert.h>
#include <kern/kernlib.h>
#include <hal/cpu.h>

#define __MEM_ALIGN 4


// The boot allocator allocates top-down from the highest memory region only.
// It does not move on to a lower region when the highest one is exhausted: the
// kernel heap is created from all memory below the lowest boot-allocated
// address, so spilling into a lower region would remove the rest of the higher
// region(s) from the heap. The boot allocations are small (scheduler, boot vcpus
// and their kernel stacks) and the smallest memory region is 256KB.
void BootAllocator_Init(BootAllocator* _Nonnull self, sys_desc_t* _Nonnull pSysDesc)
{
    assert(pSysDesc->motherboard_ram.desc_count > 0);
    const mem_desc_t* md = &pSysDesc->motherboard_ram.desc[pSysDesc->motherboard_ram.desc_count - 1];

    self->lower = md->lower;
    self->current_top = __Floor_Ptr_PowerOf2(md->upper, __MEM_ALIGN);
}

void BootAllocator_Deinit(BootAllocator* _Nonnull self)
{
    self->lower = NULL;
    self->current_top = NULL;
}

void* _Nonnull BootAllocator_Allocate(BootAllocator* _Nonnull self, size_t nbytes)
{
    assert(nbytes > 0);
    char* ptr = NULL;

    // Compare sizes first so that 'current_top - nbytes' can not wrap around
    // below address 0
    if (nbytes <= (size_t)(self->current_top - self->lower)) {
        ptr = __Floor_Ptr_PowerOf2(self->current_top - nbytes, __MEM_ALIGN);
    }
    if (ptr == NULL || ptr < self->lower) {
        fatal("BootAllocator: out of memory (%u bytes)", (unsigned int)nbytes);
        /* NOT REACHED */
    }

    self->current_top = ptr;
    return ptr;
}

void* _Nonnull BootAllocator_GetLowestAllocatedAddress(BootAllocator* _Nonnull self)
{
    return self->current_top;
}
