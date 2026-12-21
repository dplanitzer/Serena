// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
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
