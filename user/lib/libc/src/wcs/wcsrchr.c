//
//  wcsrchr.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


wchar_t * _Nullable wcsrchr(const wchar_t * _Nonnull s, wchar_t c)
{
    const wchar_t* r = NULL;

    for (;;) {
        if (*s == c) {
            r = s;
        }
        if (*s == 0) {
            return (wchar_t*)r;
        }
        
        s++;
    }
}
