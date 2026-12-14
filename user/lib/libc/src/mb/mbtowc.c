//
//  mbtowc.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <stdlib.h>

// The non-restartable functions use a local initial state on every call. UTF-8
// has no shift states and an incomplete character is an error for these
// functions. So their internal state is always the initial state between two
// calls. This is what C99 describes and it makes the functions thread-safe.

// C99 7.20.7.2. Returns the number of bytes of the character, 0 for NUL and -1
// for an invalid or incomplete character. A NULL 's' returns 0: UTF-8 isn't a
// state-dependent encoding.
int mbtowc(wchar_t * _Nullable _Restrict pwc, const char * _Nullable _Restrict s, size_t n)
{
    mbstate_t st = {0};

    if (s == NULL) {
        return 0;
    }

    const size_t r = mbrtowc(pwc, s, n, &st);
    if (r == (size_t)-2) {
        // Incomplete character
        errno = EILSEQ;
        return -1;
    }
    return (r == (size_t)-1) ? -1 : (int)r;
}

// C99 7.20.7.1: like mbtowc((wchar_t*)0, s, n)
int mblen(const char * _Nullable s, size_t n)
{
    return mbtowc(NULL, s, n);
}
