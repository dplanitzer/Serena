//
//  wcsncpy.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


// Copies at most 'n' wide characters and pads with null wide characters
wchar_t * _Nonnull wcsncpy(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n)
{
    wchar_t* p = s1;

    while (n > 0 && *s2 != 0) {
        *p++ = *s2++;
        n--;
    }
    while (n > 0) {
        *p++ = 0;
        n--;
    }
    
    return s1;
}
