// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__stdio.h"


#ifdef __VBCC__
int __v2printf(const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfiprintf(stdout, format, ap);
    va_end(ap);
    return r;
}
#endif

int iprintf(const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vfiprintf(stdout, format, ap);
    va_end(ap);
    return r;
}

int viprintf(const char * _Nonnull _Restrict format, va_list ap)
{
    return vfiprintf(stdout, format, ap);
}
