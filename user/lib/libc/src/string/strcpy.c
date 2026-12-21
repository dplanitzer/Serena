// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#if !defined(__M68K__)
#include <string.h>


char * _Nonnull strcpy(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src)
{
    char * r = dst;

    while (*src != '\0') {
        *dst++ = *src++;
    }
    *dst = '\0';

    return r;
}
#endif
