//
//  isinff.c
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// openlibm provides this function as a symbol alias which vbcc doesn't support
int isinff(float x)
{
    return __isinff(x);
}
