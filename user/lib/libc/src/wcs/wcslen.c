// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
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
