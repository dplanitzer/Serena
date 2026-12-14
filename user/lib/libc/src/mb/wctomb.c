//
//  wctomb.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <stdlib.h>


// C99 7.20.7.3. 's' must have room for at least MB_CUR_MAX bytes. Returns the
// number of bytes or -1 if 'wc' isn't a valid code point. A NULL 's' returns 0:
// UTF-8 isn't a state-dependent encoding.
int wctomb(char * _Nullable s, wchar_t wc)
{
    mbstate_t st = {0};

    if (s == NULL) {
        return 0;
    }

    const size_t r = wcrtomb(s, wc, &st);
    return (r == (size_t)-1) ? -1 : (int)r;
}
