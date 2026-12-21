//
//  cnd.h
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef di_ConditionVariable_h
#define di_ConditionVariable_h

#include <ext/nanotime.h>
#include <kern/errno.h>
#include <sched/mtx.h>
#include <hd/hd_sched.h>

// Opaque storage; see <sched/mtx.h>
typedef hd_cnd_t cnd_t;

extern void cnd_init(cnd_t* pCondVar);
extern void cnd_deinit(cnd_t* pCondVar);
extern void cnd_signal(cnd_t* pCondVar);
extern void cnd_broadcast(cnd_t* pCondVar);
extern errno_t cnd_wait(cnd_t* pCondVar, mtx_t* mtx);

// 'deadline' is an absolute UTC (CLOCK_REALTIME) time
extern errno_t cnd_timedwait(cnd_t* pCondVar, mtx_t* mtx, const nanotime_t* _Nonnull deadline);

#endif /* di_ConditionVariable_h */
