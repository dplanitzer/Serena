//
//  mbsinit.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"


// C99 7.24.6.2.1: nonzero if 'ps' is NULL or describes the initial state
int mbsinit(const mbstate_t * _Nullable ps)
{
    return (ps == NULL || __utf8_state_isinitial(__mbstate_as_utf8(ps))) ? 1 : 0;
}
