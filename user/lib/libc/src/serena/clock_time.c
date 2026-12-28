// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/clock.h>

int clock_time(clockid_t clockid, nanotime_t* _Nonnull ts)
{
    return (int)_syscall2(SC_clock_time, clockid, ts);
}
