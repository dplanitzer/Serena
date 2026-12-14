//
//  strtof.c
//  libc
//
//  Created by Dietmar Planitzer on 2/7/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>


// True if the exponent bits of the double are all set (inf or nan). Works on the
// bits because vbcc doesn't parse large decimal constants like DBL_MAX reliably.
static bool __isinfnan_d(double x)
{
    union { double d; uint32_t w[2]; } u;

    u.d = x;
    return ((u.w[0] >> 20) & 0x7ff) == 0x7ff;
}

static bool __isinf_f(float x)
{
    union { float f; uint32_t w; } u;

    u.f = x;
    return (u.w & 0x7fffffff) == 0x7f800000;
}

float strtof(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end)
{
    const double dr = strtod(str, str_end);
    // volatile forces the rounding to float precision. The FPU may otherwise
    // keep the value with more precision
    volatile float r = (float)dr;

    // The conversion rounds. A value slightly above FLT_MAX may still round to
    // FLT_MAX. A finite value that turns into infinity is an overflow (r is
    // +/-HUGE_VALF then). Infinity in the input isn't a range error. A nonzero
    // value that turns into zero is an underflow.
    if (__isinf_f(r) && !__isinfnan_d(dr)) {
        errno = ERANGE;
    }
    else if (r == 0.0f && dr != 0.0) {
        errno = ERANGE;
    }

    return r;
}
