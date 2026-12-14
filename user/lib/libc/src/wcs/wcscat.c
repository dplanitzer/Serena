//
//  wcscat.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


wchar_t * _Nonnull wcscat(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2)
{
    wchar_t* p = s1;

    while (*p != 0) {
        p++;
    }
    while ((*p++ = *s2++) != 0) {
    }
    return s1;
}
