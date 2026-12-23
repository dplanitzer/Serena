// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef AddressSpace_h
#define AddressSpace_h

#include <ext/queue.h>
#include <kern/errno.h>
#include <kobj/AnyRefs.h>
#include <kpi/types.h>
#include <stdbool.h>
#include <sched/mtx.h>


typedef struct AddressSpace {
    mtx_t                   mtx;
    queue_t/*<MemBlocks>*/  mblocks;
    size_t                  virt_size;
} AddressSpace;


extern void AddressSpace_Init(AddressSpaceRef _Nonnull self);
extern void AddressSpace_Deinit(AddressSpaceRef _Nonnull self);

extern size_t AddressSpace_GetVirtualSize(AddressSpaceRef _Nonnull self);

// Allocates a memory block of size 'nbytes' and adds it to the address space.
// 'nbytes' must be greater than 0 and a multiple of the CPU page size. Note that
// the returned memory block is only guaranteed to be word (4 byte) aligned. It
// is not page aligned.
extern errno_t AddressSpace_Allocate(AddressSpaceRef _Nonnull self, size_t nbytes, void* _Nullable * _Nonnull pOutMem);

// Removes the memory block 'mem' from the address space and frees it. 'mem' must
// be a pointer that was returned by AddressSpace_Allocate(). Returns EINVAL if
// 'mem' is not a memory block of this address space.
extern errno_t AddressSpace_Free(AddressSpaceRef _Nonnull self, void* _Nonnull mem);

// Removes and frees all mappings from the address space. The result is a
// completely empty address space that owns no memory.
extern void AddressSpace_UnmapAll(AddressSpaceRef _Nonnull self);

// Removes and frees all mappings from the address space and then adopts all
// mappings of the address space 'other'. 'self' becomes the owner of all
// mappings previously owned by 'other' and 'other' is left as an empty address
// space. This is atomic with respect to 'self' only: 'other' is not locked and
// thus it must not be accessed concurrently (e.g. it is a private address space
// under construction).
extern void AddressSpace_AdoptMappingsFrom(AddressSpaceRef _Nonnull self, AddressSpaceRef _Nonnull other);

// Finds the memory block that contains the address 'addr'. Returns true and the
// base address and size of the block if there is one and false otherwise. Does
// not take the address space lock. Only meant to be used by the fatal error path
// where the lock may be held by the vcpu that crashed. The result is best-effort.
extern bool AddressSpace_FindBlockUnlocked(AddressSpaceRef _Nonnull self, const void* _Nullable addr, char* _Nullable * _Nonnull pOutBase, size_t* _Nonnull pOutSize);

#endif /* AddressSpace_h */
