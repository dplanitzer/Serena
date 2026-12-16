//
//  hd_rc_posix.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#if defined(__unix__) || (defined(__APPLE__) && defined(__MACH__))

#include "hd_rc.h"

// The gcc/clang __atomic builtins work on plain (non-_Atomic) integers, which
// is what the dd package's ref_count_t is.

void hd_rc_retain(volatile int* rc)
{
    __atomic_fetch_add(rc, 1, __ATOMIC_SEQ_CST);
}

int hd_rc_release(volatile int* rc)
{
    return (__atomic_sub_fetch(rc, 1, __ATOMIC_SEQ_CST) == 0) ? 1 : 0;
}

int hd_rc_getcount(volatile int* rc)
{
    return __atomic_load_n(rc, __ATOMIC_SEQ_CST);
}

#endif /* __POSIX__ */
