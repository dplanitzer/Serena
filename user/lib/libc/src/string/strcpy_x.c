// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#if !defined(__M68K__)
#include <ext/string.h>


// Similar to strcpy() but returns a pointer that points to the '\0 at the
// destination aka the end of the copied string. Exists so that we can actually
// use this and strcat() to compose strings without having to iterate over the
// same string multiple times.
char * _Nonnull strcpy_x(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src)
{
    while (*src != '\0') {
        *dst++ = *src++;
    }
    *dst = '\0';

    return dst;
}
#endif
