// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/evm.h>

int evm_create(size_t post_capacity)
{
    return (int)_syscall1(SC_evm_create, post_capacity);
}
