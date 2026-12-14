//
//  mbrlen.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"


// C99 7.24.6.3.1: like mbrtowc(NULL, s, n, ps) but with its own internal state
size_t mbrlen(const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;

    return mbrtowc(NULL, s, n, (ps) ? ps : &gState);
}
