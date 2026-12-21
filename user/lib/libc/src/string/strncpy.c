// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <string.h>


char * _Nonnull strncpy(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src, size_t n)
{
    char *r = dst;

    while (n > 0 && *src != '\0') {
        *dst++ = *src++;
        n--;
    }
    while (n-- > 0) {
        *dst++ = '\0';
    }

    return r;
}
