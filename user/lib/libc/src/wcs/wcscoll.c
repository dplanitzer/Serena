//
//  wcscoll.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


// The "C" locale collates in code point order
int wcscoll(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2)
{
    return wcscmp(s1, s2);
}
