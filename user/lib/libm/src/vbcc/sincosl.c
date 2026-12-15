//
//  sincosl.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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
