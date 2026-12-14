//
//  localtime_r.c
//  libc
//
//  Created by Dietmar Planitzer on 8/18/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <time.h>


struct tm * _Nullable localtime_r(const time_t * _Nonnull _Restrict timer, struct tm * _Nonnull _Restrict buf)
{
    // Serena has no time zones yet. Local time is UTC
    return gmtime_r(timer, buf);
}
