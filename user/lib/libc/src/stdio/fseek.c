// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"


int fseek(FILE * _Nonnull s, long offset, int whence)
{
    __flock(s);
    const int r = __fseeko(s, (off_t)offset, whence);
    __funlock(s);

    return r;
}
