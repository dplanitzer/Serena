// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdio.h>
#include <stdarg.h>


int printf(const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfprintf(stdout, format, ap);
    va_end(ap);
    return r;
}

int vprintf(const char *_Nonnull _Restrict format, va_list ap)
{
    return vfprintf(stdout, format, ap);
}
