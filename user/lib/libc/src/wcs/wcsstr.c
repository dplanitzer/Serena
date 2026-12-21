// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <wchar.h>


wchar_t * _Nullable wcsstr(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2)
{
    const size_t len = wcslen(s2);

    if (len == 0) {
        return (wchar_t*)s1;
    }

    for (; *s1 != 0; s1++) {
        if (*s1 == *s2 && wcsncmp(s1, s2, len) == 0) {
            return (wchar_t*)s1;
        }
    }
    
    return NULL;
}
