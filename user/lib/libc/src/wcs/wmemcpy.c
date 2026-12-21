// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <wchar.h>
#include <string.h>


wchar_t * _Nonnull wmemcpy(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n)
{
    return (wchar_t*)memcpy(s1, s2, n * sizeof(wchar_t));
}
