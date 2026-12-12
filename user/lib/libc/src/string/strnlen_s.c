//
//  strnlen_s.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <string.h>


size_t strnlen_s(const char * _Nullable str, size_t maxlen)
{
    size_t len = 0;

    if (str) {
        while (len < maxlen && str[len] != '\0') {
            len++;
        }
    }

    return len;
}
