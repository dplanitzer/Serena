//
//  strxfrm.c
//  libc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <string.h>


// The transformation of the "C" locale is the identity transformation. At most
// 'n' characters including the terminating '\0' are written to 's1'. Thus 's1'
// may be NULL if 'n' is 0. Returns the length of the transformed string. The
// contents of 's1' are indeterminate if the returned length is >= 'n'. We leave
// 's1' untouched in this case.
size_t strxfrm(char * _Nullable _Restrict s1, const char * _Nonnull _Restrict s2, size_t n)
{
    const size_t len = strlen(s2);

    if (len < n) {
        memcpy(s1, s2, len + 1);
    }

    return len;
}
