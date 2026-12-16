//
//  mtx.h
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef di_mtx_h
#define di_mtx_h

#include <hd/hd_sched.h>

// The lock is opaque storage here. The hd package maps it to the host's lock
// type, so that the dd package and the kernel sources never see host headers.
typedef hd_mtx_t mtx_t;

extern void mtx_init(mtx_t* self);
extern void mtx_deinit(mtx_t* self);
extern void mtx_lock(mtx_t* self);
extern void mtx_unlock(mtx_t* self);

#endif /* di_mtx_h */
