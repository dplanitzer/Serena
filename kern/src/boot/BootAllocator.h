//
//  BootAllocator.h
//  kernel
//
//  Created by Dietmar Planitzer on 8/12/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef BootAllocator_h
#define BootAllocator_h

#include <stddef.h>
#include <hal/sys_desc.h>


typedef struct BootAllocator {
    char* _Nonnull  lower;          // Lower bound of the memory region we allocate from
    char* _Nonnull  current_top;    // Lowest allocated address so far
} BootAllocator;


extern void BootAllocator_Init(BootAllocator* _Nonnull self, sys_desc_t* _Nonnull pSysDesc);
extern void BootAllocator_Deinit(BootAllocator* _Nonnull self);

// Allocates a memory block that is able to hold at least 'nbytes' and that is
// 4-byte aligned. Memory is allocated top-down from the highest memory region,
// which is CPU-only RAM if the machine has any. Halts the machine if the region
// is exhausted. Note that this function never returns NULL.
extern void* _Nonnull BootAllocator_Allocate(BootAllocator* _Nonnull self, size_t nbytes);

// Returns the lowest address used by the boot allocator. This address is 4-byte
// aligned.
extern void* _Nonnull BootAllocator_GetLowestAllocatedAddress(BootAllocator* _Nonnull self);

#endif /* BootAllocator_h */
