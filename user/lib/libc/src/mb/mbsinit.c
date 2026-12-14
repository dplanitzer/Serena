//
//  mbsinit.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"


// C99 7.24.6.2.1: nonzero if 'ps' is NULL or describes the initial state. This
// includes no pending surrogate or UTF-8 code units of the uchar.h functions
int mbsinit(const mbstate_t * _Nullable ps)
{
    if (ps == NULL) {
        return 1;
    }

    const __mb_state_t* st = __mbstate_as_mb(ps);
    return (__utf8_state_isinitial(&st->utf8) && st->surrogate == 0 && st->ipending == st->npending) ? 1 : 0;
}
