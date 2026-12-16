//
//  hd_rc.h
//  diskimage
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef HD_RC_H
#define HD_RC_H

// Atomic retain count operations on a plain int for the dd package. The dd
// package and the kernel sources it compiles must only see standard C
// declarations, so the host's atomic operations are used here in the hd
// package (hd_rc_posix.c, hd_rc_win32.c). The dd package uses these through
// the bridge header <ext/rc.h>. This header uses plain C types only.

// Atomically increments the retain count 'rc'.
extern void hd_rc_retain(volatile int* rc);

// Atomically decrements the retain count 'rc'. Returns 1 if it has reached
// zero and 0 otherwise.
extern int hd_rc_release(volatile int* rc);

// Atomically reads the retain count 'rc'.
extern int hd_rc_getcount(volatile int* rc);

#endif /* HD_RC_H */
