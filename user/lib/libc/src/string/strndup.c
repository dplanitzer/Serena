// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#define __STDC_WANT_LIB_EXT1__ 1
#include <string.h>
#include <stdlib.h>


char * _Nullable strndup(const char * _Nonnull src, size_t size)
{
    const size_t len = strnlen_s(src, size);
    char* dst = malloc(len + 1);

    if (dst) {
        memcpy(dst, src, len);
        dst[len] = '\0';
    }
    return dst;
}
