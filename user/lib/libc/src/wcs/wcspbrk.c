// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <wchar.h>


wchar_t * _Nullable wcspbrk(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2)
{
    s1 += wcscspn(s1, s2);
    return (*s1 != 0) ? (wchar_t*)s1 : NULL;
}
