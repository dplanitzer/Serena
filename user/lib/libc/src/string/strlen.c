//
//  strlen.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//
#if !defined(__M68K__)
#include <string.h>


size_t strlen(const char * _Nonnull str)
{
    size_t len = 0;

    while (str[len] != '\0') {
        len++;
    }

    return len;
}
#endif
