//
//  acoshf.c
//  libm
//
//  Created by Dietmar Planitzer on 12/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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
