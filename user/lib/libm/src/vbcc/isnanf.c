// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// openlibm provides this function as a symbol alias which vbcc doesn't support
int isnanf(float x)
{
    return __isnanf(x);
}
