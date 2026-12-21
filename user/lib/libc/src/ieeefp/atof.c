// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <stdlib.h>


double atof(const char * _Nonnull str)
{
    return strtod(str, NULL);
}
