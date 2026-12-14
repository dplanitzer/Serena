//
//  asctime.c
//  libc
//
//  Created by Dietmar Planitzer on 2/27/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <time.h>
#include <stdio.h>


// asctime(localtime(timer)). Returns NULL on failure
char * _Nullable ctime(const time_t * _Nonnull timer)
{
    struct tm* lt = localtime(timer);

    return (lt) ? asctime(lt) : NULL;
}
