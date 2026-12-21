// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"


void clearerr(FILE *_Nonnull s)
{
    __flock(s);
    s->flags.hasError = 0;
    s->flags.hasEof = 0;
    __funlock(s);
}

int feof(FILE * _Nonnull s)
{
    __flock(s);
    const int r = (s->flags.hasEof) ? EOF : 0;
    __funlock(s);

    return r;
}

int ferror(FILE * _Nonnull s)
{
    __flock(s);
    const int r = (s->flags.hasError) ? EOF : 0;
    __funlock(s);

    return r;
}
