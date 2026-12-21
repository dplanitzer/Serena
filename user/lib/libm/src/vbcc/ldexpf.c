// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// openlibm provides this function as a symbol alias which vbcc doesn't support
float ldexpf(float x, int exp)
{
    return scalbnf(x, exp);
}
