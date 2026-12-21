// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <wchar.h>


wchar_t * _Nullable wmemchr(const wchar_t * _Nonnull s, wchar_t c, size_t n)
{
    while (n > 0) {
        if (*s == c) {
            return (wchar_t*)s;
        }
        
        s++;
        n--;
    }
    return NULL;
}
