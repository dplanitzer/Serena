//
//  mktime.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <errno.h>
#include <limits.h>
#include "gregorian_calendar.h"

// Years beyond this can't be represented by a time_t anyway. The limit keeps
// the calendar calculation from overflowing.
#define MAX_YEAR    1000000ll


// C99 7.23.2.3: the fields of 'timeptr' aren't restricted to their normal
// ranges. E.g. tm_mday = 32 is a day in the next month and tm_min = -1 is the
// last minute of the previous hour. The fields are folded into one number of
// seconds with 64 bit arithmetic which handles any combination of values. All
// fields are then normalized by gmtime_r() which also sets tm_wday and tm_yday.
// tm_wday and tm_yday are ignored on input. Serena has no time zones yet, so
// local time is UTC and tm_isdst is set to 0.
// Returns (time_t)-1 and leaves 'timeptr' unchanged if the time can't be
// represented. Note that (time_t)-1 is also the valid time 1969-12-31 23:59:59.
time_t mktime(struct tm * _Nonnull timeptr)
{
    // Fold the month into the year (floor division)
    long long year = (long long)timeptr->tm_year + 1900;
    int mon = timeptr->tm_mon;

    year += mon / 12;
    mon %= 12;
    if (mon < 0) {
        mon += 12;
        year--;
    }

    if (year < -MAX_YEAR || year > MAX_YEAR) {
        errno = EOVERFLOW;
        return (time_t)-1;
    }


    // Days since 1970-01-01 and seconds. The day of the month is added linearly
    const long long days = (long long)__gc_days_from_civil((int)year, (unsigned)(mon + 1), 1) + (long long)timeptr->tm_mday - 1;
    const long long secs = days * 86400ll
        + (long long)timeptr->tm_hour * 3600ll
        + (long long)timeptr->tm_min * 60ll
        + (long long)timeptr->tm_sec;

    // time_t is a long
    if (secs < (long long)LONG_MIN || secs > (long long)LONG_MAX) {
        errno = EOVERFLOW;
        return (time_t)-1;
    }


    const time_t r = (time_t)secs;
    (void) gmtime_r(&r, timeptr);

    return r;
}
