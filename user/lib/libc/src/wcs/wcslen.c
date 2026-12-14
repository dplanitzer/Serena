//
//  wcslen.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


size_t wcslen(const wchar_t * _Nonnull s)
{
    const wchar_t* p = s;

    while (*p != 0) {
        p++;
    }
    return (size_t)(p - s);
}
