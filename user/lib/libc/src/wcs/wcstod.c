//
//  wcstod.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__wcs.h"
#include <stdlib.h>

// C99 7.24.4.1: the wide string is converted with the narrow strtoX() function
// that has the same behavior. See __wcs_numstr()

double wcstod(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr)
{
    char sbuf[__WCS_NUMBUF_SIZE];
    const wchar_t* start;
    char* end;
    char* str = __wcs_numstr(nptr, sbuf, sizeof(sbuf), &start);
    double r = 0;

    if (str) {
        r = strtod(str, &end);
        if (endptr) {
            *endptr = __wcs_numend(nptr, start, str, end);
        }
        __wcs_numstr_free(str, sbuf);
    }
    else if (endptr) {
        *endptr = (wchar_t*)nptr;
    }
    return r;
}

float wcstof(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr)
{
    char sbuf[__WCS_NUMBUF_SIZE];
    const wchar_t* start;
    char* end;
    char* str = __wcs_numstr(nptr, sbuf, sizeof(sbuf), &start);
    float r = 0;

    if (str) {
        r = strtof(str, &end);
        if (endptr) {
            *endptr = __wcs_numend(nptr, start, str, end);
        }
        __wcs_numstr_free(str, sbuf);
    }
    else if (endptr) {
        *endptr = (wchar_t*)nptr;
    }
    return r;
}

long double wcstold(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr)
{
    char sbuf[__WCS_NUMBUF_SIZE];
    const wchar_t* start;
    char* end;
    char* str = __wcs_numstr(nptr, sbuf, sizeof(sbuf), &start);
    long double r = 0;

    if (str) {
        r = strtold(str, &end);
        if (endptr) {
            *endptr = __wcs_numend(nptr, start, str, end);
        }
        __wcs_numstr_free(str, sbuf);
    }
    else if (endptr) {
        *endptr = (wchar_t*)nptr;
    }
    return r;
}
