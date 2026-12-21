// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/synch.h>
#include <serena/_syscall.h>


int woa_wait(volatile atomic_int* _Nonnull addr, int expected, int flags, const nanotime_t* _Nullable wtp)
{
    return (int)_syscall(SC_woa_wait, addr, expected, flags, wtp);
}
