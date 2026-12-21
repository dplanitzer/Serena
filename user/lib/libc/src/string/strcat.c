// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#if !defined(__M68K__)
#include <string.h>


char * _Nonnull strcat(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src)
{
    char* r = dst;

    if (*src == '\0') {
        return r;
    }

    // 'dst' may point to a string - skip it
    while (*dst != '\0') {
        dst++;
    }

    // Append a copy of 'src' to the destination
    while (*src != '\0') {
        *dst++ = *src++;
    }
    *dst = '\0';

    return r;
}
#endif
