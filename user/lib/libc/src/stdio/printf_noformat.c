// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <stdio.h>


#ifdef __VBCC__

int __v0printf(const char * _Nonnull _Restrict format, ...)
{
    return fputs(format, stdout);
}

#endif
