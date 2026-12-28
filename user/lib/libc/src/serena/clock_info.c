// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/clock.h>
#include <serena/_syscall.h>


int clock_info(clockid_t clockid, int flavor, clock_info_ref _Nonnull info)
{
    return (int)_syscall3(SC_clock_info, clockid, flavor, info);
}
