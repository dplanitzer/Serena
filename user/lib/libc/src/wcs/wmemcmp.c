//
//  wmemcmp.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <wchar.h>


int wmemcmp(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2, size_t n)
{
    while (n > 0) {
        if (*s1 != *s2) {
            return (*s1 < *s2) ? -1 : 1;
        }
        
        s1++;
        s2++;
        n--;
    }
    return 0;
}
