// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <__stdlib.h>


int atexit(void (* _Nonnull func)(void))
{
    int r = -1;

    spin_lock(&__gAtExitLock);
    if (!__gIsExiting && func && __gAtExitFuncsCount < ATEXIT_MAX) {
        __gAtExitFuncs[__gAtExitFuncsCount++] = func;
        r = 0;
    }
    spin_unlock(&__gAtExitLock);

    return r;
}
