// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#if !defined(__M68K__)
#include <string.h>


int strcmp(const char * _Nonnull lhs, const char * _Nonnull rhs)
{
    while (*lhs == *rhs) {
        if (*lhs == '\0') {
            return 0;
        }
        lhs++; rhs++;
    }

    return (*((const unsigned char*)lhs) < *((const unsigned char*)rhs)) ? -1 : 1;
}
#endif
