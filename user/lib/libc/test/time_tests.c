//
//  time_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <limits.h>
#include <string.h>
#include <time.h>
#include "asserts.h"

static void check_tm(int line, time_t t, int year, int mon, int mday, int hour, int min, int sec, int wday, int yday)
{
    struct tm tm;

    if (gmtime_r(&t, &tm) == NULL
        || tm.tm_year != year - 1900 || tm.tm_mon != mon - 1 || tm.tm_mday != mday
        || tm.tm_hour != hour || tm.tm_min != min || tm.tm_sec != sec
        || tm.tm_wday != wday || tm.tm_yday != yday || tm.tm_isdst != 0) {
        Assert(__func__, line, "%ld: %d-%d-%d %d:%d:%d wd %d yd %d", (long)t,
            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_wday, tm.tm_yday);
    }

    // Round trip
    if (mktime(&tm) != t) {
        Assert(__func__, line, "mktime(gmtime_r(%ld)) failed", (long)t);
    }
}

static struct tm make_tm(int year, int mon, int mday, int hour, int min, int sec)
{
    struct tm tm = {0};

    tm.tm_year = year - 1900;
    tm.tm_mon = mon - 1;
    tm.tm_mday = mday;
    tm.tm_hour = hour;
    tm.tm_min = min;
    tm.tm_sec = sec;
    return tm;
}


void time_test(int argc, char *argv[])
{
    struct tm tm;

    // gmtime_r() including negative times and the limits of time_t
    check_tm(__LINE__, 0, 1970, 1, 1, 0, 0, 0, 4, 0);
    check_tm(__LINE__, -1, 1969, 12, 31, 23, 59, 59, 3, 364);
    check_tm(__LINE__, LONG_MAX, 2038, 1, 19, 3, 14, 7, 2, 18);
    check_tm(__LINE__, LONG_MIN, 1901, 12, 13, 20, 45, 52, 5, 346);
    check_tm(__LINE__, 951782400, 2000, 2, 29, 0, 0, 0, 2, 59);    // leap day


    // mktime() normalizes out-of-range fields
    tm = make_tm(2024, 1, 32, 0, 0, 0);         // January 32nd
    assert_long_eq(1706745600l, mktime(&tm));
    assert_int_eq(1, tm.tm_mon);
    assert_int_eq(1, tm.tm_mday);
    assert_int_eq(31, tm.tm_yday);

    tm = make_tm(2023, 13, 1, 0, 0, 0);         // month 13
    assert_long_eq(1704067200l, mktime(&tm));
    assert_int_eq(124, tm.tm_year);
    assert_int_eq(0, tm.tm_mon);

    tm = make_tm(2024, 3, 1, 0, -1, 0);         // minute -1
    assert_long_eq(1709251140l, mktime(&tm));
    assert_int_eq(1, tm.tm_mon);
    assert_int_eq(29, tm.tm_mday);
    assert_int_eq(23, tm.tm_hour);
    assert_int_eq(59, tm.tm_min);


    // Not representable: (time_t)-1, EOVERFLOW and the struct is unchanged
    tm = make_tm(2039, 1, 1, 0, 0, 0);
    errno = 0;
    assert_long_eq(-1l, mktime(&tm));
    assert_int_eq(EOVERFLOW, errno);
    assert_int_eq(139, tm.tm_year);


    // asctime(): exactly the C99 format in 26 bytes. Out of range fields fail
    char buf[32];
    memset(buf, 'x', sizeof(buf));
    tm = make_tm(1973, 9, 6, 1, 3, 52);
    (void) mktime(&tm);
    assert_not_null(asctime_r(&tm, buf));
    assert_int_eq(0, strcmp(buf, "Thu Sep  6 01:03:52 1973\n"));
    assert_int_eq('x', buf[26]);
    tm.tm_mday = 16;
    tm.tm_wday = 0;
    assert_int_eq(0, strcmp(asctime(&tm), "Sun Sep 16 01:03:52 1973\n"));
    tm.tm_mon = -1;
    assert_null(asctime_r(&tm, buf));
}
