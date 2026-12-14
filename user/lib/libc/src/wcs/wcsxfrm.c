//
//  wcsxfrm.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


// The "C" locale: the transformed string is the string itself. Returns its
// length. 's1' receives a copy if it has room for it including the null wide
// character. Its contents are indeterminate otherwise.
size_t wcsxfrm(wchar_t * _Nullable _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n)
{
    const size_t len = wcslen(s2);

    if (len < n) {
        wmemcpy(s1, s2, len + 1);
    }
    return len;
}
