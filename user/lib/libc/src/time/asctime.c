// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <time.h>
#include <stdio.h>


char * _Nullable asctime(const struct tm * _Nonnull timeptr)
{
    static char __gAscTimeBuffer[26];

    return asctime_r(timeptr, __gAscTimeBuffer);
}
