// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <math.h>

// The openlibm version is a table of hexadecimal floating-point literals which
// vbcc doesn't support
double exp2(double x)
{
    return pow(2.0, x);
}
