//
//  strdup.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/20/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE)

#include "strdup.h"
#include <stdlib.h>
#include <string.h>

char *strdup(const char *src)
{
    const size_t lenWithNul = strlen(src) + 1;
    char* dst = malloc(lenWithNul);

    if (dst) {
        memcpy(dst, src, lenWithNul);
    }
    return dst;
}

#endif
