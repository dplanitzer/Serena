// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <string.h>
#include <stddef.h>


void * _Nullable memchr(const void * _Nonnull ptr, int c, size_t n)
{
    const unsigned char *p = ptr;
    const unsigned char uc = (unsigned char)c;

    while (n-- > 0) {
        if (*p == uc) {
            return (void *)p;
        }
        p++;
    }

    return NULL;
}
