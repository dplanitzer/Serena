//
//  gmtime_r.c
//  libc
//
//  Created by Dietmar Planitzer on 8/18/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <errno.h>
#include <stddef.h>
#include "gregorian_calendar.h"


// Converts the calendar time 'timer' to UTC broken-down time. Works for all
// time_t values including negative ones (before 1970).
struct tm * _Nullable gmtime_r(const time_t * _Nonnull _Restrict timer, struct tm * _Nonnull _Restrict buf)
{
    int y;
    unsigned m, d;

    if (timer == NULL || buf == NULL) {
        errno = EINVAL;
        return NULL;
    }


    // Floor division so that the seconds of the day are always in [0, 86399]
    const time_t t = *timer;
    days_t days = (days_t)(t / 86400);
    long secs = (long)(t % 86400);
    if (secs < 0) {
        secs += 86400;
        days--;
    }

    __gc_civil_from_days(days, &y, &m, &d);
    buf->tm_year = y - 1900;
    buf->tm_mon = (int)m - 1;
    buf->tm_mday = (int)d;
    buf->tm_hour = (int)(secs / 3600);
    buf->tm_min = (int)((secs / 60) % 60);
    buf->tm_sec = (int)(secs % 60);
    buf->tm_wday = (int)__gc_weekday_from_days(days);
    buf->tm_yday = (int)(days - __gc_days_from_civil(y, 1, 1));
    buf->tm_isdst = 0;

    return buf;
}
