// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__stdio.h"


#ifdef __VBCC__
int __v2scanf(const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfiscanf(stdin, format, ap);
    va_end(ap);
    return r;
}
#endif

int iscanf(const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfiscanf(stdin, format, ap);
    va_end(ap);
    return r;
}

int viscanf(const char * _Nonnull _Restrict format, va_list ap)
{
    return vfiscanf(stdin, format, ap);
}
