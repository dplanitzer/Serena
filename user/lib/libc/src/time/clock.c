//
//  clock.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <serena/clock.h>

clock_t clock(void)
{
    // XXX should actually return the time since process start
    nanotime_t ts;
    
    // C99 7.23.2.1: (clock_t)-1 if the time isn't available
    if (clock_time(CLOCK_MONOTONIC, &ts) != 0) {
        return (clock_t)-1;
    }

    // A 32 bit clock_t in milliseconds wraps around after about 49.7 days. The
    // unsigned arithmetic keeps the difference of two clock() values correct
    // across one wrap-around.
    return ts.tv_sec * CLOCKS_PER_SEC + ts.tv_nsec / ((1000l * 1000l * 1000l) / CLOCKS_PER_SEC);
}
