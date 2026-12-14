//
//  fgetws.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__utf8.h>


// C99 7.24.3.2: reads at most n - 1 wide characters. Stops after a new-line.
// Returns NULL if EOF is hit before the first character or on an error
wchar_t * _Nullable fgetws(wchar_t * _Nonnull _Restrict ws, int n, FILE * _Nonnull _Restrict s)
{
    wchar_t* r = NULL;
    wchar_t* p = ws;
    int nread = 0;
    int res = 1;

    __flock(s);
    __fensure_no_eof(s);
    __fensure_readable(s);
    __fensure_wide_oriented(s);
    __fensure_direction(s, __kStreamDirection_In);

    if (n < 1) {
        errno = EINVAL;
        goto catch;
    }

    while (nread < n - 1) {
        unsigned int wc;

        res = __fgetwc(s, &wc);
        if (res != 1) {
            break;
        }

        *p++ = (wchar_t)wc;
        nread++;
        if (wc == '\n') {
            break;
        }
    }

    if (res == __FWC_EOF) {
        s->flags.hasEof = 1;
    }
    if (res < 0) {
        // The array contents are indeterminate on an error
        s->flags.hasError = 1;
    }
    else if (nread > 0 || n == 1) {
        *p = 0;
        r = ws;
    }

catch:
    __funlock(s);
    return r;
}
