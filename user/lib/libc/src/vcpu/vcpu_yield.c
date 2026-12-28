// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>


void vcpu_yield(void)
{
    (void)_syscall0(SC_vcpu_yield);
}
