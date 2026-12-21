// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <time.h>
#include <stdio.h>


// asctime(localtime(timer)). Returns NULL on failure
char * _Nullable ctime(const time_t * _Nonnull timer)
{
    struct tm* lt = localtime(timer);

    return (lt) ? asctime(lt) : NULL;
}
