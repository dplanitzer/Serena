// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <wchar.h>
#include <string.h>


wchar_t * _Nonnull wmemmove(wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2, size_t n)
{
    return (wchar_t*)memmove(s1, s2, n * sizeof(wchar_t));
}
