//
//  wcschr.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


wchar_t * _Nullable wcschr(const wchar_t * _Nonnull s, wchar_t c)
{
    for (;;) {
        if (*s == c) {
            return (wchar_t*)s;
        }
        if (*s == 0) {
            return NULL;
        }
        s++;
    }
}
