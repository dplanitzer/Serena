//
//  remquol.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// long double == double on vbcc. See math.h
long double remquol(long double x, long double y, int* quo)
{
    return remquo(x, y, quo);
}
