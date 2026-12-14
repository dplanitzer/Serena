//
//  wcsncat.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


// Appends at most 'n' wide characters and always a null wide character
wchar_t * _Nonnull wcsncat(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n)
{
    wchar_t* p = s1;

    while (*p != 0) {
        p++;
    }
    while (n > 0 && *s2 != 0) {
        *p++ = *s2++;
        n--;
    }
    *p = 0;
    return s1;
}
