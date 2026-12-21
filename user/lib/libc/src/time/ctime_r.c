// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <time.h>
#include <stdio.h>


// POSIX: returns 'buf' or NULL on failure. 'buf' must be at least 26 bytes long
char * _Nullable ctime_r(const time_t * _Nonnull _Restrict timer, char * _Nonnull _Restrict buf)
{
    struct tm lt;

    if (localtime_r(timer, &lt) == NULL) {
        return NULL;
    }
    return asctime_r(&lt, buf);
}
