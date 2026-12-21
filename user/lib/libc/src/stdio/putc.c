// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__stdio.h"

// stdio.h also defines putc() as a macro. C99 7.1.4 requires a real function too
#undef putc


int putc(int ch, FILE * _Nonnull s)
{
    return fputc(ch, s);
}
