// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// long double == double on vbcc. See math.h
void sincosl(long double x, long double* s, long double* c)
{
    double sd, cd;

    sincos(x, &sd, &cd);
    *s = sd;
    *c = cd;
}
