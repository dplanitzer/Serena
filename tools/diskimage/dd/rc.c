// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

// The kernel's retain count API (<ext/rc.h>) on top of the host atomics in the
// hd package (hd/hd_rc_posix.c, hd/hd_rc_win32.c)

#include <ext/rc.h>
#include <hd/hd_rc.h>


void rc_retain(volatile ref_count_t* _Nonnull rc)
{
    hd_rc_retain(rc);
}

bool rc_release(volatile ref_count_t* _Nonnull rc)
{
    return (hd_rc_release(rc) != 0) ? true : false;
}

int rc_getcount(volatile ref_count_t* _Nonnull rc)
{
    return hd_rc_getcount(rc);
}
