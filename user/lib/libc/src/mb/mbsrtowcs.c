//
//  mbsrtowcs.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"


// C99 7.24.6.4.1. The input is decoded one byte at a time so that no byte past
// the terminating NUL is ever read. 'len' and '*src' are only used and updated
// if 'dst' isn't NULL. Returns the number of wide characters stored without the
// terminating null wide character or (size_t)-1 with errno set to EILSEQ.
// '*src' points to the invalid character in this case.
size_t mbsrtowcs(wchar_t * _Nullable _Restrict dst, const char * _Nullable * _Nonnull _Restrict src, size_t len, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;
    __utf8_state_t* st = __mbstate_as_utf8((ps) ? ps : &gState);
    const char* p = *src;
    const char* cstart = p;
    size_t nwc = 0;

    while (dst == NULL || nwc < len) {
        uint32_t cp;
        const int r = __utf8_decode(st, p, 1, &cp);

        p++;
        if (r == __UTF8_INCOMPLETE) {
            continue;
        }
        if (r == __UTF8_INVALID) {
            if (dst) {
                *src = cstart;
            }
            errno = EILSEQ;
            return (size_t)-1;
        }

        if (dst) {
            dst[nwc] = (wchar_t)cp;
        }
        if (cp == 0) {
            // The decoder is in the initial state again
            if (dst) {
                *src = NULL;
            }
            return nwc;
        }

        nwc++;
        cstart = p;
    }

    // 'len' wide characters were stored. '*src' points past the last character
    // that was converted
    *src = p;
    return nwc;
}
