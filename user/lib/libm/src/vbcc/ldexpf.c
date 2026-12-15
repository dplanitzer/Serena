//
//  ldexpf.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// openlibm provides this function as a symbol alias which vbcc doesn't support
float ldexpf(float x, int exp)
{
    return scalbnf(x, exp);
}
