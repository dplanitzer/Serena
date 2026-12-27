// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/evm.h>

int evm_create(size_t post_capacity)
{
    int d;

    return (_syscall(SC_evm_create, post_capacity, &d) == 0) ? d : -1;
}
