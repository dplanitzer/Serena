// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>


int sprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vsprintf(buffer, format, ap);
    va_end(ap);
    return r;
}

int vsprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, va_list ap)
{
    return vsnprintf(buffer, SIZE_MAX, format, ap);
}
