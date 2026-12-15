//
//  nexttowardf.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// Returns the next float after 'x' in the direction of 'y'. 'y' is a long
// double (== double on vbcc) and may lie between two floats. Thus step towards
// +/-infinity instead of towards '(float)y', which could be equal to 'x'.
float nexttowardf(float x, long double y)
{
    if (isnan(x) || isnan(y)) {
        return (float)(x + y);
    }
    if ((long double)x == y) {
        return (float)y;
    }

    return nextafterf(x, ((long double)x < y) ? HUGE_VALF : -HUGE_VALF);
}
