// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__stdio.h"

// stdio.h also defines getc() as a macro. C99 7.1.4 requires a real function too
#undef getc


int getc(FILE * _Nonnull s)
{
    return fgetc(s);
}
