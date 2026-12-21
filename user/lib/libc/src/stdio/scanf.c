// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "__stdio.h"


int scanf(const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfscanf(stdin, format, ap);
    va_end(ap);
    return r;
}

int vscanf(const char * _Nonnull _Restrict format, va_list ap)
{
    return vfscanf(stdin, format, ap);
}
