// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <ext/string.h>


char * _Nonnull strncpy_x(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src, size_t n)
{
    while (n > 0 && *src != '\0') {
        *dst++ = *src++;
        n--;
    }
    *dst = '\0';

    return dst;
}
