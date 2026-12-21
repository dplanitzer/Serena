// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <string.h>


size_t strnlen_s(const char * _Nullable str, size_t maxlen)
{
    size_t len = 0;

    if (str) {
        while (len < maxlen && str[len] != '\0') {
            len++;
        }
    }

    return len;
}
