//
//  wmemset.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


wchar_t * _Nonnull wmemset(wchar_t * _Nonnull s, wchar_t c, size_t n)
{
    wchar_t* p = s;

    while (n > 0) {
        *p++ = c;
        n--;
    }
    
    return s;
}
