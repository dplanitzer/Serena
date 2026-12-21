// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <vm/AddressSpace.h>


SYSCALL_2(vm_allocate, size_t nbytes, void * _Nullable * _Nonnull pOutMem)
{
    return AddressSpace_Allocate(&(vp->proc->addr_space), pa->nbytes, pa->pOutMem);
}
