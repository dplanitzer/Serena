//
//  hd_rc_win32.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#if defined(_WIN32) || defined(_WIN64)

#include "hd_rc.h"
#include <windows.h>

// The Interlocked functions operate on a LONG, which has the size and
// representation of an int on Windows (an array with a negative size fails to
// compile otherwise)
typedef char hd_check_long_size[(sizeof(LONG) == sizeof(int)) ? 1 : -1];

void hd_rc_retain(volatile int* rc)
{
    InterlockedIncrement((volatile LONG*)rc);
}

int hd_rc_release(volatile int* rc)
{
    return (InterlockedDecrement((volatile LONG*)rc) == 0) ? 1 : 0;
}

int hd_rc_getcount(volatile int* rc)
{
    // A compare-exchange that never changes the value is an atomic read
    return (int)InterlockedCompareExchange((volatile LONG*)rc, 0, 0);
}

#endif /* _WIN32 */
