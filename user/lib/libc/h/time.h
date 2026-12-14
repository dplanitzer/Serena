//
//  time.h
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _TIME_H
#define _TIME_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_null.h>
#include <_size.h>
#include <kpi/_time.h>

__CPP_BEGIN

// ms resolution
#define CLOCKS_PER_SEC  1000ul

// Calendar time
struct tm {
    int tm_sec;     // Seconds [0, 60]
    int tm_min;     // Minutes [0, 59]
    int tm_hour;    // Hours (since midnight) [0, 23]
    int tm_mday;    // Day of the month [1, 31]
    int tm_mon;     // Months (since January) [0, 11]
    int tm_year;    // Years since 1900
    int tm_wday;    // Days since Sunday [0, 6]
    int tm_yday;    // Days since January 1 [0, 365]
    int tm_isdst;   // Daylight Saving Time indicator
};


extern clock_t clock(void);
extern time_t time(time_t * _Nullable timer);


extern time_t mktime(struct tm * _Nonnull timeptr);

extern struct tm * _Nullable localtime(const time_t * _Nonnull timer);
extern struct tm * _Nullable gmtime(const time_t * _Nonnull timer);
extern char * _Nullable asctime(const struct tm * _Nonnull timeptr);
extern char * _Nullable ctime(const time_t * _Nonnull timer);


#ifdef _POSIX_SOURCE
extern struct tm * _Nullable localtime_r(const time_t * _Nonnull _Restrict timer, struct tm * _Nonnull _Restrict buf);
extern struct tm * _Nullable gmtime_r(const time_t * _Nonnull _Restrict timer, struct tm * _Nonnull _Restrict buf);
extern char * _Nullable asctime_r(const struct tm * _Nonnull _Restrict timeptr, char * _Nonnull _Restrict buf);
extern char * _Nullable ctime_r(const time_t * _Nonnull _Restrict timer, char * _Nonnull _Restrict buf);
#endif


extern size_t strftime(char * _Nonnull _Restrict s, size_t maxsize, const char * _Nonnull _Restrict format, const struct tm * _Nonnull _Restrict timeptr);


extern double difftime(time_t time1, time_t time0);

__CPP_END

#endif /* _TIME_H */
