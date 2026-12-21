// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <string.h>


char * _Nonnull strncat(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src, size_t n)
{
    char *p = &dst[strlen(dst)];

    while (n > 0 && *src != '\0') {
        *p++ = *src++;
        n--;
    }
    *p = '\0';

    return dst;
}
