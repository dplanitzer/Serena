//
//  calloc.c
//  libc
//
//  Created by Dietmar Planitzer on 8/24/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/ckdint.h>
#include "__malloc.h"


void * _Nullable calloc(size_t num, size_t size)
{
    size_t len;

    // The product must not overflow (C99 7.20.3.1). size_t is an unsigned long
    if (ckd_ulong_mul(&len, num, size)) {
        errno = ENOMEM;
        return NULL;
    }

    void *p = malloc(len);

    if (p) {
        memset(p, 0, len);
    }
    return p;
}
