// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
long double lgammal_r(long double x, int* signgamp)
{
    return lgamma_r(x, signgamp);
}
