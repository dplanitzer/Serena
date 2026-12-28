// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/synch.h>
#include <serena/_syscall.h>


int woa_wakeup(volatile atomic_int* _Nonnull addr, int flags)
{
    return (int)_syscall2(SC_woa_wakeup, addr, flags);
}
