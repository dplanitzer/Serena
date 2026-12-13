//
//  siprintf.c
//  libc
//
//  Created by Dietmar Planitzer on 2/8/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdarg.h>
#include "__stdio.h"
#include <stdint.h>


#ifdef __VBCC__
int __v2sprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vsniprintf(buffer, SIZE_MAX, format, ap);
    va_end(ap);
    return r;
}
#endif

int siprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    const int r = vsniprintf(buffer, SIZE_MAX, format, ap);
    va_end(ap);
    return r;
}

int vsiprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, va_list ap)
{
    return vsniprintf(buffer, SIZE_MAX, format, ap);
}
