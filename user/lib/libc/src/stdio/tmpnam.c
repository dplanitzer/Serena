// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <ext/stdio.h>


char * _Nullable tmpnam(char * _Nullable filename)
{
    static char gTmpnamBuffer[L_tmpnam];

    return tmpnam_r((filename) ? filename : gTmpnamBuffer);
}
