//
//  strftime.c
//  libc
//
//  Created by Dietmar Planitzer on 2/27/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <stdbool.h>
#include "gregorian_calendar.h"


// Output state. At most maxsize - 1 characters are written so that there is
// always room for the trailing NUL.
typedef struct sfbuf {
    char* _Nonnull  s;
    size_t          maxsize;
    size_t          n;          // number of characters written
    bool            overflow;   // the output didn't fit
} sfbuf_t;


static const char* const gWeekdayName[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};

static const char* const gMonthName[12] = {
    "January", "February", "March", "April", "May", "June", "July",
    "August", "September", "October", "November", "December"
};


static void _put_char(sfbuf_t* _Nonnull b, char ch)
{
    if (b->n + 1 < b->maxsize) {
        b->s[b->n++] = ch;
    }
    else {
        b->overflow = true;
    }
}

// Writes at most 'maxlen' characters of 'str'
static void _put_str(sfbuf_t* _Nonnull b, const char* _Nonnull str, int maxlen)
{
    while (*str != '\0' && maxlen-- > 0) {
        _put_char(b, *str++);
    }
}

// Writes 'v' in decimal with at least 'width' digits padded with 'pad'
static void _put_num(sfbuf_t* _Nonnull b, long v, int width, char pad)
{
    char tmp[12];
    int i = 0;
    const bool isNeg = (v < 0);
    unsigned long u = (isNeg) ? 0ul - (unsigned long)v : (unsigned long)v;

    do {
        tmp[i++] = (char)('0' + (int)(u % 10));
        u /= 10;
    } while (u > 0);

    if (isNeg) {
        _put_char(b, '-');
        width--;
    }
    while (width-- > i) {
        _put_char(b, pad);
    }
    while (i > 0) {
        _put_char(b, tmp[--i]);
    }
}

// Names are looked up only for values in range. '?' otherwise
static const char* _Nonnull _name(const char* const _Nonnull * _Nonnull tab, int count, int idx)
{
    return (idx >= 0 && idx < count) ? tab[idx] : "?";
}

// Floor division and modulo for the century and year of the century
static long _floor_div(long a, long b)
{
    long q = a / b;
    return (a % b < 0) ? q - 1 : q;
}

static long _floor_mod(long a, long b)
{
    const long r = a % b;
    return (r < 0) ? r + b : r;
}

// Number of ISO 8601 weeks in the year 'y': 53 if December 31st is a Thursday
// or December 31st of the previous year is a Wednesday. 52 otherwise
static int _iso_weeks_in_year(long y)
{
    if (y < -1000000 || y > 1000000) {
        return 52;
    }

    const unsigned wd = __gc_weekday_from_days(__gc_days_from_civil((int)y, 12, 31));
    const unsigned wdp = __gc_weekday_from_days(__gc_days_from_civil((int)y - 1, 12, 31));
    return (wd == 4 || wdp == 3) ? 53 : 52;
}

// ISO 8601 week number and week-based year. Weeks start on Monday and week 1
// is the week that contains January 4th
static void _iso_week(const struct tm* _Nonnull tm, long* _Nonnull pYear, int* _Nonnull pWeek)
{
    long year = 1900l + tm->tm_year;
    const int wdayMon = (tm->tm_wday + 6) % 7;     // 0 = Monday
    int week = (tm->tm_yday - wdayMon + 10) / 7;

    if (week < 1) {
        year--;
        week = _iso_weeks_in_year(year);
    }
    else if (week > _iso_weeks_in_year(year)) {
        year++;
        week = 1;
    }

    *pYear = year;
    *pWeek = week;
}

static void _format(sfbuf_t* _Nonnull b, const char* _Nonnull format, const struct tm* _Nonnull tm)
{
    while (*format != '\0') {
        if (*format != '%') {
            _put_char(b, *format++);
            continue;
        }

        format++;

        // The E and O modifiers select alternative representations. The "C"
        // locale has none
        if ((*format == 'E' || *format == 'O') && format[1] != '\0') {
            format++;
        }

        const long year = 1900l + tm->tm_year;
        const char ch = *format;
        long isoYear;
        int isoWeek;

        if (ch == '\0') {
            // A lone '%' at the end of the format string
            _put_char(b, '%');
            break;
        }
        format++;

        switch (ch) {
            case 'a':   _put_str(b, _name(gWeekdayName, 7, tm->tm_wday), 3); break;
            case 'A':   _put_str(b, _name(gWeekdayName, 7, tm->tm_wday), 100); break;
            case 'b':
            case 'h':   _put_str(b, _name(gMonthName, 12, tm->tm_mon), 3); break;
            case 'B':   _put_str(b, _name(gMonthName, 12, tm->tm_mon), 100); break;
            case 'c':   _format(b, "%a %b %e %H:%M:%S %Y", tm); break;
            case 'C':   _put_num(b, _floor_div(year, 100), 2, '0'); break;
            case 'd':   _put_num(b, tm->tm_mday, 2, '0'); break;
            case 'D':   _format(b, "%m/%d/%y", tm); break;
            case 'e':   _put_num(b, tm->tm_mday, 2, ' '); break;
            case 'F':   _format(b, "%Y-%m-%d", tm); break;
            case 'g':
                _iso_week(tm, &isoYear, &isoWeek);
                _put_num(b, _floor_mod(isoYear, 100), 2, '0');
                break;
            case 'G':
                _iso_week(tm, &isoYear, &isoWeek);
                _put_num(b, isoYear, 1, '0');
                break;
            case 'H':   _put_num(b, tm->tm_hour, 2, '0'); break;
            case 'I':   _put_num(b, (tm->tm_hour % 12 == 0) ? 12 : tm->tm_hour % 12, 2, '0'); break;
            case 'j':   _put_num(b, tm->tm_yday + 1, 3, '0'); break;
            case 'm':   _put_num(b, tm->tm_mon + 1, 2, '0'); break;
            case 'M':   _put_num(b, tm->tm_min, 2, '0'); break;
            case 'n':   _put_char(b, '\n'); break;
            case 'p':   _put_str(b, (tm->tm_hour < 12) ? "AM" : "PM", 2); break;
            case 'r':   _format(b, "%I:%M:%S %p", tm); break;
            case 'R':   _format(b, "%H:%M", tm); break;
            case 'S':   _put_num(b, tm->tm_sec, 2, '0'); break;
            case 't':   _put_char(b, '\t'); break;
            case 'T':   _format(b, "%H:%M:%S", tm); break;
            case 'u':   _put_num(b, (tm->tm_wday == 0) ? 7 : tm->tm_wday, 1, '0'); break;
            case 'U':   _put_num(b, (tm->tm_yday + 7 - tm->tm_wday) / 7, 2, '0'); break;
            case 'V':
                _iso_week(tm, &isoYear, &isoWeek);
                _put_num(b, isoWeek, 2, '0');
                break;
            case 'w':   _put_num(b, tm->tm_wday, 1, '0'); break;
            case 'W':   _put_num(b, (tm->tm_yday + 7 - (tm->tm_wday + 6) % 7) / 7, 2, '0'); break;
            case 'x':   _format(b, "%m/%d/%y", tm); break;
            case 'X':   _format(b, "%H:%M:%S", tm); break;
            case 'y':   _put_num(b, _floor_mod(year, 100), 2, '0'); break;
            case 'Y':   _put_num(b, year, 1, '0'); break;
            case 'z':
                // Serena has no time zones yet: UTC. Nothing if unknown
                if (tm->tm_isdst >= 0) {
                    _put_str(b, "+0000", 5);
                }
                break;
            case 'Z':
                if (tm->tm_isdst >= 0) {
                    _put_str(b, "UTC", 3);
                }
                break;
            case '%':   _put_char(b, '%'); break;

            default:
                // Undefined conversion: copied as is
                _put_char(b, '%');
                _put_char(b, ch);
                break;
        }
    }
}


// C99 7.23.3.5. Formats 'timeptr' in the "C" locale. Returns the number of
// characters written without the trailing NUL. Returns 0 if the result
// including the trailing NUL doesn't fit into 'maxsize' bytes. The contents of
// 's' are indeterminate in this case. Fields that are outside of their normal
// range don't cause out of bounds accesses: names print as '?'.
size_t strftime(char * _Nonnull _Restrict s, size_t maxsize, const char * _Nonnull _Restrict format, const struct tm * _Nonnull _Restrict timeptr)
{
    sfbuf_t b;

    b.s = s;
    b.maxsize = maxsize;
    b.n = 0;
    b.overflow = false;

    _format(&b, format, timeptr);

    if (b.overflow || maxsize == 0) {
        return 0;
    }

    s[b.n] = '\0';
    return b.n;
}
