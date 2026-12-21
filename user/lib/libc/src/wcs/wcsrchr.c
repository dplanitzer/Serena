// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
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
