//
//  strtoll.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdlib.h>
#include <__itoa.h>


long long strtoll(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end, int base)
{
    long long r;
    const int err = __strtoi64(str, str_end, base, &r);

    if (err != 0) {
        errno = err;
    }

    return r;
}

long long atoll(const char * _Nonnull str)
{
    long long r;
    const int err = __strtoi64(str, NULL, 10, &r);

    if (err != 0) {
        errno = err;
    }

    return r;
}
