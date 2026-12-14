//
//  asctime.c
//  libc
//
//  Created by Dietmar Planitzer on 1/9/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <errno.h>
#include <stdio.h>
#include "gregorian_calendar.h"

// "Sun Sep 16 01:03:52 1973\n" plus the trailing NUL
#define ASCTIME_BUF_SIZE    26


// Formats the time in the C99 7.23.3.1 format. 'buf' must be at least 26 bytes
// long (POSIX). Returns NULL and sets errno to EOVERFLOW if a field is outside
// its normal range or the year isn't in [-999, 9999]. The result wouldn't fit
// into the buffer otherwise.
char * _Nullable asctime_r(const struct tm * _Nonnull _Restrict timeptr, char * _Nonnull _Restrict buf)
{
    const long year = 1900l + timeptr->tm_year;

    if (timeptr->tm_wday < 0 || timeptr->tm_wday > 6
        || timeptr->tm_mon < 0 || timeptr->tm_mon > 11
        || timeptr->tm_mday < 1 || timeptr->tm_mday > 31
        || timeptr->tm_hour < 0 || timeptr->tm_hour > 23
        || timeptr->tm_min < 0 || timeptr->tm_min > 59
        || timeptr->tm_sec < 0 || timeptr->tm_sec > 60
        || year < -999 || year > 9999) {
        errno = EOVERFLOW;
        return NULL;
    }

    snprintf(buf, ASCTIME_BUF_SIZE, "%.3s %.3s%3d %.2d:%.2d:%.2d %ld\n",
                __gc_abbrev_wday(timeptr->tm_wday),
                __gc_abbrev_ymon(timeptr->tm_mon + 1),
                timeptr->tm_mday,
                timeptr->tm_hour,
                timeptr->tm_min,
                timeptr->tm_sec,
                year);
    return buf;
}
