//
//  wcstoul.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__wcs.h"
#include <stdlib.h>

// C99 7.24.4.1: the wide string is converted with the narrow strtoX() function
// that has the same behavior. See __wcs_numstr()

unsigned long wcstoul(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr, int base)
{
    char sbuf[__WCS_NUMBUF_SIZE];
    const wchar_t* start;
    char* end;
    char* str = __wcs_numstr(nptr, sbuf, sizeof(sbuf), &start);
    unsigned long r = 0;

    if (str) {
        r = strtoul(str, &end, base);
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

unsigned long long wcstoull(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr, int base)
{
    char sbuf[__WCS_NUMBUF_SIZE];
    const wchar_t* start;
    char* end;
    char* str = __wcs_numstr(nptr, sbuf, sizeof(sbuf), &start);
    unsigned long long r = 0;

    if (str) {
        r = strtoull(str, &end, base);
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
