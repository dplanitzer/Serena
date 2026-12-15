//
//  modfl.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// long double == double on vbcc. See math.h
long double modfl(long double x, long double* iptr)
{
    double ip;
    const double r = modf(x, &ip);

    *iptr = ip;
    return r;
}
