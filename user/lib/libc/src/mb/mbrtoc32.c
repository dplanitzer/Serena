//
//  mbrtoc32.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <uchar.h>


// C11 7.28.1.3: a char32_t is a UTF-32 code unit like a wchar_t. Each function
// has its own internal state
size_t mbrtoc32(char32_t * _Nullable _Restrict pc32, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;

    return mbrtowc(pc32, s, n, (ps) ? ps : &gState);
}

// C11 7.28.1.4
size_t c32rtomb(char * _Nullable _Restrict s, char32_t c32, mbstate_t * _Nullable _Restrict ps)
{
    static mbstate_t gState;

    return wcrtomb(s, c32, (ps) ? ps : &gState);
}
