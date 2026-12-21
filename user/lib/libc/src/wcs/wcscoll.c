// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <wchar.h>


// The "C" locale collates in code point order
int wcscoll(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2)
{
    return wcscmp(s1, s2);
}
