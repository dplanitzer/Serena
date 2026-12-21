//
//  rwmtx.h
//  diskimage
//
//  Created by Dietmar Planitzer on 4/23/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef di_rwmtx_h
#define di_rwmtx_h

#include <kern/errno.h>
#include <hd/hd_sched.h>

// Opaque storage; see <sched/mtx.h>
typedef hd_rwmtx_t rwmtx_t;

extern void rwmtx_init(rwmtx_t* self);
extern void rwmtx_deinit(rwmtx_t* self);
extern errno_t rwmtx_rdlock(rwmtx_t* self);
extern errno_t rwmtx_wrlock(rwmtx_t* self);
extern errno_t rwmtx_unlock(rwmtx_t* self);

#endif /* di_rwmtx_h */
