//
//  exp2.c
//  libm
//
//  Created by Dietmar Planitzer on 12/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// The openlibm version is a table of hexadecimal floating-point literals which
// vbcc doesn't support
double exp2(double x)
{
    return pow(2.0, x);
}
