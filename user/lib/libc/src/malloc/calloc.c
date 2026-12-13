//
//  calloc.c
//  libc
//
//  Created by Dietmar Planitzer on 8/24/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "__malloc.h"


void * _Nullable calloc(size_t num, size_t size)
{
    // The product must not overflow (C99 7.20.3.1)
    if (size != 0 && num > SIZE_MAX / size) {
        errno = ENOMEM;
        return NULL;
    }

    const size_t len = num * size;
    void *p = malloc(len);

    if (p) {
        memset(p, 0, len);
    }
    return p;
}
