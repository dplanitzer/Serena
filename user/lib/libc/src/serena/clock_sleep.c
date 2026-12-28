// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/clock.h>
#include <serena/_syscall.h>

int clock_sleep(clockid_t clockid, int flags, const nanotime_t* _Nonnull wtp)
{
    return (int)_syscall3(SC_clock_sleep, clockid, flags, wtp);
}
