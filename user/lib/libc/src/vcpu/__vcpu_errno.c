// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>


int* _Nonnull __vcpu_errno(void)
{
    return (int*)_syscall(SC_vcpu_errno);
}
