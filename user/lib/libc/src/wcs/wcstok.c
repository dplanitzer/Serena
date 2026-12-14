//
//  wcstok.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


// C99 7.24.4.5.7. The state is kept in '*ptr' instead of a static variable
wchar_t * _Nullable wcstok(wchar_t * _Nullable _Restrict s1, const wchar_t * _Nonnull _Restrict s2, wchar_t * _Nullable * _Nonnull _Restrict ptr)
{
    wchar_t* s = (s1) ? s1 : *ptr;

    if (s == NULL) {
        return NULL;
    }

    // Skip leading delimiters
    s += wcsspn(s, s2);
    if (*s == 0) {
        *ptr = NULL;
        return NULL;
    }

    // Find the end of the token
    wchar_t* e = s + wcscspn(s, s2);
    if (*e != 0) {
        *e = 0;
        *ptr = e + 1;
    }
    else {
        *ptr = NULL;
    }
    return s;
}
