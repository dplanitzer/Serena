//
//  asctime.c
//  libc
//
//  Created by Dietmar Planitzer on 2/27/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <stdio.h>


char * _Nullable asctime(const struct tm * _Nonnull timeptr)
{
    static char __gAscTimeBuffer[26];

    return asctime_r(timeptr, __gAscTimeBuffer);
}
