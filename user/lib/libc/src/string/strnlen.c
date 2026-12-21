// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <string.h>


size_t strnlen(const char * _Nonnull str, size_t maxlen)
{
    size_t len = 0;

    while (len < maxlen && str[len] != '\0') {
        len++;
    }

    return len;
}
