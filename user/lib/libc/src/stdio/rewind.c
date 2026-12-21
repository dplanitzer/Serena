// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"


void rewind(FILE * _Nonnull s)
{
    __flock(s);
    (void) __fseeko(s, 0ll, SEEK_SET);
    s->flags.hasError = 0;
    __funlock(s);
}
