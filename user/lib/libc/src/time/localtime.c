// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <time.h>


struct tm * _Nullable localtime(const time_t * _Nonnull timer)
{
    static struct tm gLocaltimeBuffer;

    return localtime_r(timer, &gLocaltimeBuffer);
}
