//
//  memcmp.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <string.h>


int memcmp(const void *lhs, const void *rhs, size_t n)
{
    unsigned char *plhs = (unsigned char *)lhs;
    unsigned char *prhs = (unsigned char *)rhs;
    
    while (n-- > 0) {
        if (*plhs != *prhs) {
            return (*plhs < *prhs) ? -1 : 1;
        }
        plhs++; prhs++;
    }

    return 0;
}
