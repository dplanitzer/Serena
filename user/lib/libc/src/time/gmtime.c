// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <time.h>


struct tm * _Nullable gmtime(const time_t * _Nonnull timer)
{
    static struct tm gGmTimeBuffer;

    return gmtime_r(timer, &gGmTimeBuffer);
}
