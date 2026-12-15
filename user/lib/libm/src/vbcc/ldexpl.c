//
//  ldexpl.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// long double == double on vbcc. See math.h
long double ldexpl(long double x, int exp)
{
    return scalbn(x, exp);
}
