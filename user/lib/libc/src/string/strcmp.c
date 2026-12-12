//
//  strcmp.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//
#if !defined(__M68K__)
#include <string.h>


int strcmp(const char * _Nonnull lhs, const char * _Nonnull rhs)
{
    while (*lhs == *rhs) {
        if (*lhs == '\0') {
            return 0;
        }
        lhs++; rhs++;
    }

    return (*((const unsigned char*)lhs) < *((const unsigned char*)rhs)) ? -1 : 1;
}
#endif
