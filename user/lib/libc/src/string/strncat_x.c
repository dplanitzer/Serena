// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <ext/string.h>


// Returns a pointer to the trailing '\0' of 'dst'. Even if 'src' is an empty string
char * _Nonnull strncat_x(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src, size_t n)
{
    char *p = &dst[strlen(dst)];

    while (n > 0 && *src != '\0') {
        *p++ = *src++;
        n--;
    }
    *p = '\0';

    return p;
}
