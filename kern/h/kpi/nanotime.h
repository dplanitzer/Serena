//
//  _nanotime.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __KPI_NANOTIME_H
#define __KPI_NANOTIME_H 1

#include <kpi/_time.h>

// Type to identify a clock
typedef int clockid_t;


// Time counted since the system was booted. This is a monotonic clock that does
// not undergo adjustments to keep it aligned with a wall time reference clock.
#define CLOCK_MONOTONIC 0


// If specified then the wait time passed to clock_sleep() is an absolute
// time; otherwise the wait time is interpreted as a duration.
#define TIMER_ABSTIME   2


// Time conversion factors
#define NSEC_PER_SEC    1000000000l
#define USEC_PER_SEC    1000000l
#define MSEC_PER_SEC    1000l


typedef struct nanotime {
    time_t  tv_sec;
    long    tv_nsec;    // 0..<1billion
} nanotime_t;

// Milliseconds
typedef long mseconds_t;

// Microseconds
typedef long useconds_t;

#endif /* __KPI_NANOTIME_H */
