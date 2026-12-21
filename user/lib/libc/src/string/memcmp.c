// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <string.h>


int memcmp(const void * _Nonnull lhs, const void * _Nonnull rhs, size_t n)
{
    const unsigned char *plhs = lhs;
    const unsigned char *prhs = rhs;

    while (n-- > 0) {
        if (*plhs != *prhs) {
            return (*plhs < *prhs) ? -1 : 1;
        }
        plhs++; prhs++;
    }

    return 0;
}
