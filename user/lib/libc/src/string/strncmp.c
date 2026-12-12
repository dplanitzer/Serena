//
//  strncmp.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <string.h>


int strncmp(const char * _Nonnull lhs, const char * _Nonnull rhs, size_t n)
{
    while (n > 0 && *lhs == *rhs) {
        if (*lhs == '\0') {
            return 0;
        }
        lhs++; rhs++; n--;
    }

    if (n == 0) {
        return 0;
    }

    return (*(const unsigned char*)lhs < *(const unsigned char*)rhs) ? -1 : 1;
}
