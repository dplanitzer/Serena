// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>


int __coninit(void)
{
    return (int)_syscall(SC_coninit);
}
