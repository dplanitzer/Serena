// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/vm.h>
#include <serena/_syscall.h>


int vm_allocate(size_t nbytes, void* _Nullable * _Nonnull ptr)
{
    return (int)_syscall2(SC_vm_allocate, nbytes, ptr);
}
