// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <fenv.h>
#include <math.h>

// openlibm doesn't come with a float version of acosh()
float acoshf(float x)
{
    // vbcc folds the expression that acosh() uses to generate a NaN to 0
    if (x < 1.0f) {
        feraiseexcept(FE_INVALID);
        return NAN;
    }

    return (float)acosh(x);
}
