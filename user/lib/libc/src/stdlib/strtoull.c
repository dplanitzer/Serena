// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <errno.h>
#include <stdlib.h>
#include <inttypes.h>
#include <limits.h>
#include <__itoa.h>


unsigned long long strtoull(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end, int base)
{
    unsigned long long r;
    const int err = __strtou64(str, str_end, base, &r);

    if (err != 0) {
        errno = err;
    }

    return r;
}
