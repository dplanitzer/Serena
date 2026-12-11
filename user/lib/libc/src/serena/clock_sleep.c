//
//  clock_sleep.c
//  libc
//
//  Created by Dietmar Planitzer on 5/15/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <serena/clock.h>
#include <serena/_syscall.h>

int clock_sleep(clockid_t clockid, int flags, const nanotime_t* _Nonnull wtp)
{
    return (int)_syscall(SC_clock_sleep, clockid, flags, wtp);
}
