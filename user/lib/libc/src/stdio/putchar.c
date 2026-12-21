// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"


int putchar(int ch)
{
    return putc(ch, stdout);
}
