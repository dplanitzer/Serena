//
//  strncat.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <string.h>


char * _Nonnull strncat(char * _Nonnull _Restrict dst, const char * _Nonnull _Restrict src, size_t n)
{
    char *p = &dst[strlen(dst)];

    while (n > 0 && *src != '\0') {
        *p++ = *src++;
        n--;
    }
    *p = '\0';

    return dst;
}
