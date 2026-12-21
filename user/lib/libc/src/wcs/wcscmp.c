// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <wchar.h>


// wchar_t is unsigned. The wide characters are compared as such
int wcscmp(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2)
{
    while (*s1 == *s2 && *s1 != 0) {
        s1++;
        s2++;
    }
    return (*s1 < *s2) ? -1 : ((*s1 > *s2) ? 1 : 0);
}
