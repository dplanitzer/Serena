//
//  scalbnl.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// long double == double on vbcc. See math.h
long double scalbnl(long double x, int n)
{
    return scalbn(x, n);
}
