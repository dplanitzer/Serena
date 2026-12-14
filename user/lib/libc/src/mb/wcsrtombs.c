//
//  wcsrtombs.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <string.h>


// C99 7.24.6.4.2. 'len' and '*src' are only used and updated if 'dst' isn't
// NULL. Conversion stops before a character that wouldn't fit completely into
// the 'len' bytes. Returns the number of bytes stored without the terminating
// NUL or (size_t)-1 with errno set to EILSEQ. '*src' points to the invalid wide
// character in this case. UTF-8 has no shift states. So 'ps' doesn't influence
// the result.
size_t wcsrtombs(char * _Nullable _Restrict dst, const wchar_t * _Nullable * _Nonnull _Restrict src, size_t len, mbstate_t * _Nullable _Restrict ps)
{
    const wchar_t* p = *src;
    size_t nb = 0;
    char buf[__UTF8_MAX];

    for (;;) {
        const wchar_t wc = *p;
        const int r = __utf8_encode((uint32_t)wc, buf);

        if (r == __UTF8_INVALID) {
            if (dst) {
                *src = p;
            }
            errno = EILSEQ;
            return (size_t)-1;
        }

        if (dst) {
            if (nb + (size_t)r > len) {
                // Doesn't fit
                *src = p;
                return nb;
            }
            memcpy(&dst[nb], buf, (size_t)r);
        }

        if (wc == 0) {
            if (dst) {
                *src = NULL;
            }
            return nb;
        }

        nb += (size_t)r;
        p++;
    }
}
