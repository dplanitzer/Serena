//
//  time.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <serena/clock.h>

time_t time(time_t * _Nullable timer)
{
    nanotime_t ts;
    time_t r;

    // XXX Serena has no real-time clock yet. CLOCK_MONOTONIC is the time since
    // boot. So this returns a date shortly after 1/1/1970 for now. C99 accepts
    // this as the best approximation that is available.
    // C99 7.23.2.4: (time_t)-1 if the calendar time isn't available. This value
    // is also stored in *timer.
    if (clock_time(CLOCK_MONOTONIC, &ts) == 0) {
        r = ts.tv_sec;
    }
    else {
        r = (time_t)-1;
    }

    if (timer) {
        *timer = r;
    }
    return r;
}
