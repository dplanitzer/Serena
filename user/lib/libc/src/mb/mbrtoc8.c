//
//  mbrtoc8.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <uchar.h>


// C23 7.30.1.3: the first UTF-8 code unit of a character is stored together
// with the number of bytes consumed. Each following code unit is stored by a
// call that returns (size_t)-3 and consumes no input. The multibyte encoding is
// UTF-8 itself. The input is validated nevertheless
size_t mbrtoc8(char8_t * _Nullable _Restrict pc8, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;
    __mb_state_t* st = __mbstate_as_mb((ps) ? ps : &gState);
    uint32_t cp;

    // A NULL 's' is mbrtoc8(NULL, "", 1, ps)
    if (s == NULL) {
        pc8 = NULL;
        s = "";
        n = 1;
    }

    if (st->ipending < st->npending) {
        if (pc8) {
            *pc8 = st->units[st->ipending];
        }
        st->ipending++;
        if (st->ipending == st->npending) {
            st->ipending = 0;
            st->npending = 0;
        }
        return __MB_STORED_PENDING;
    }

    if (n == 0) {
        return (size_t)-2;
    }

    const int r = __utf8_decode(&st->utf8, s, n, &cp);
    if (r == __UTF8_INCOMPLETE) {
        return (size_t)-2;
    }
    if (r == __UTF8_INVALID) {
        errno = EILSEQ;
        return (size_t)-1;
    }

    const int nunits = __utf8_encode(cp, (char*)st->units);
    if (pc8) {
        *pc8 = st->units[0];
    }
    if (nunits > 1) {
        st->npending = (unsigned char)nunits;
        st->ipending = 1;
    }

    return (cp == 0) ? 0 : (size_t)r;
}

// C23 7.30.1.4: collects UTF-8 code units until a character is complete and
// writes it then. Returns 0 while the character is incomplete
size_t c8rtomb(char * _Nullable _Restrict s, char8_t c8, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;
    __mb_state_t* st = __mbstate_as_mb((ps) ? ps : &gState);
    char buf[__UTF8_MAX];
    uint32_t cp;

    // A NULL 's' is c8rtomb(buf, 0, ps) with an internal buffer
    if (s == NULL) {
        s = buf;
        c8 = 0;
    }

    const char ch = (char)c8;
    const int r = __utf8_decode(&st->utf8, &ch, 1, &cp);
    if (r == __UTF8_INCOMPLETE) {
        return 0;
    }
    if (r == __UTF8_INVALID) {
        errno = EILSEQ;
        return (size_t)-1;
    }

    return (size_t)__utf8_encode(cp, s);
}
