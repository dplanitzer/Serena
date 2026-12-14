//
//  mbrtoc16.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <uchar.h>


// C11 7.28.1.1: characters beyond U+FFFF are stored as a surrogate pair. The
// high surrogate is stored together with the number of bytes consumed. The low
// surrogate is stored by the next call which returns (size_t)-3 and consumes no
// input
size_t mbrtoc16(char16_t * _Nullable _Restrict pc16, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;
    __mb_state_t* st = __mbstate_as_mb((ps) ? ps : &gState);
    uint32_t cp;

    // A NULL 's' is mbrtoc16(NULL, "", 1, ps)
    if (s == NULL) {
        pc16 = NULL;
        s = "";
        n = 1;
    }

    if (st->surrogate != 0) {
        if (pc16) {
            *pc16 = st->surrogate;
        }
        st->surrogate = 0;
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

    if (cp >= 0x10000) {
        cp -= 0x10000;
        if (pc16) {
            *pc16 = (char16_t)(0xd800 + (cp >> 10));
        }
        st->surrogate = (unsigned short)(0xdc00 + (cp & 0x3ff));
    }
    else if (pc16) {
        *pc16 = (char16_t)cp;
    }

    return (cp == 0) ? 0 : (size_t)r;
}

// C11 7.28.1.2: a high surrogate is only remembered and no bytes are written.
// The following low surrogate writes the complete character. An unpaired
// surrogate is an encoding error
size_t c16rtomb(char * _Nullable _Restrict s, char16_t c16, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;
    __mb_state_t* st = __mbstate_as_mb((ps) ? ps : &gState);
    char buf[__UTF8_MAX];
    uint32_t cp;

    // A NULL 's' is c16rtomb(buf, 0, ps) with an internal buffer
    if (s == NULL) {
        s = buf;
        c16 = 0;
    }

    const bool isHigh = (c16 >= 0xd800 && c16 <= 0xdbff);
    const bool isLow = (c16 >= 0xdc00 && c16 <= 0xdfff);

    if (st->surrogate != 0) {
        const unsigned short hi = st->surrogate;

        st->surrogate = 0;
        if (!isLow) {
            errno = EILSEQ;
            return (size_t)-1;
        }
        cp = 0x10000 + (((uint32_t)hi - 0xd800) << 10) + ((uint32_t)c16 - 0xdc00);
    }
    else if (isHigh) {
        st->surrogate = c16;
        return 0;
    }
    else if (isLow) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    else {
        cp = c16;
    }

    return (size_t)__utf8_encode(cp, s);
}
