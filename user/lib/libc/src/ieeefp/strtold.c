//
//  strtold.c
//  libc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <assert.h>
#include <stdlib.h>

// vbcc uses the same 64 bit IEEE format for long double and double
__STATIC_ASSERT(sizeof(long double) == sizeof(double), long_double_is_double);


long double strtold(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end)
{
    return strtod(str, str_end);
}
