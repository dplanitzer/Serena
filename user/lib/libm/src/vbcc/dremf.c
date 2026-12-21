// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// openlibm declares this BSD name of remainderf() but doesn't implement it
float dremf(float x, float y)
{
    return remainderf(x, y);
}
