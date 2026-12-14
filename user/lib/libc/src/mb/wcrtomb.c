//
//  wcrtomb.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"


// C99 7.24.6.3.3. UTF-8 has no shift states. So 'ps' doesn't influence the
// result. 's' must have room for at least MB_CUR_MAX bytes.
size_t wcrtomb(char * _Nullable _Restrict s, wchar_t wc, mbstate_t * _Nullable _Restrict ps)
{
    char buf[__UTF8_MAX];

    // A NULL 's' is wcrtomb(buf, L'\0', ps) with an internal buffer
    if (s == NULL) {
        s = buf;
        wc = 0;
    }

    const int r = __utf8_encode((uint32_t)wc, s);
    if (r == __UTF8_INVALID) {
        errno = EILSEQ;
        return (size_t)-1;
    }

    if (wc == 0 && ps) {
        __utf8_state_init(__mbstate_as_utf8(ps));
    }
    return (size_t)r;
}
