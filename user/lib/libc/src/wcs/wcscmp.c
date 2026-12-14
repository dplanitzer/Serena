//
//  wcscmp.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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
