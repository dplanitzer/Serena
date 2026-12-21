// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <time.h>


double difftime(time_t time1, time_t time0)
{
    return (double)time1 - (double)time0;
}
