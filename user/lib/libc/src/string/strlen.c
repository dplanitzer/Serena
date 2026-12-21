// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#if !defined(__M68K__)
#include <string.h>


size_t strlen(const char * _Nonnull str)
{
    size_t len = 0;

    while (str[len] != '\0') {
        len++;
    }

    return len;
}
#endif
