// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// See exp2.c. The double result is rounded once to float
float exp2f(float x)
{
    return (float)exp2(x);
}
