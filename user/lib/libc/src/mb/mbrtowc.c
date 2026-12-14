//
//  mbrtowc.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"


// C99 7.24.6.3.2
size_t mbrtowc(wchar_t * _Nullable _Restrict pwc, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;
    __utf8_state_t* st = __mbstate_as_utf8((ps) ? ps : &gState);
    uint32_t cp;

    // A NULL 's' is mbrtowc(NULL, "", 1, ps). It returns the state to the
    // initial state or reports an incomplete character as an encoding error
    if (s == NULL) {
        pwc = NULL;
        s = "";
        n = 1;
    }

    if (n == 0) {
        return (size_t)-2;
    }

    const int r = __utf8_decode(st, s, n, &cp);
    if (r == __UTF8_INCOMPLETE) {
        return (size_t)-2;
    }
    if (r == __UTF8_INVALID) {
        errno = EILSEQ;
        return (size_t)-1;
    }

    if (pwc) {
        *pwc = (wchar_t)cp;
    }
    return (cp == 0) ? 0 : (size_t)r;
}
