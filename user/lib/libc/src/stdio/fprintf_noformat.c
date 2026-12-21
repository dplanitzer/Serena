// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <stdio.h>


#ifdef __VBCC__

int __v0fprintf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...)
{
    return fputs(format, s);
}

#endif
