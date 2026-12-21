//
//  exp2f.c
//  libm
//
//  Created by Dietmar Planitzer on 12/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// See exp2.c. The double result is rounded once to float
float exp2f(float x)
{
    return (float)exp2(x);
}
