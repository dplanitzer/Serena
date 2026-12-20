//
//  cnd.h
//  kernel
//
//  Created by Dietmar Planitzer on 4/7/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#ifndef _CND_H
#define _CND_H 1

#include <sched/mtx.h>
#include <sched/waitqueue.h>


// A condition variable. See cnd_wait_abortable() and cnd_timedwait_abortable()
// for waits that are interrupted by aborting signals.
typedef struct cnd {
    struct waitqueue    wq;
} cnd_t;


// Initializes a new condition variable.
extern void cnd_init(cnd_t* _Nonnull self);

// Deinitializes the condition variables.
extern void cnd_deinit(cnd_t* _Nonnull self);


// Signals the condition variable. This will wake up one waiter.
#define cnd_signal(__self) \
_cnd_wake(__self, false, 0)

// Signals the condition variable. This will wake up one waiter.
#define cnd_signal_with_boost(__self, __boost) \
_cnd_wake(__self, false, __boost)


// Broadcasts the condition variable. This will wake up all waiters.
#define cnd_broadcast(__self) \
_cnd_wake(__self, true, 0)

// Broadcasts the condition variable. This will wake up all waiters.
#define cnd_broadcast_with_boost(__self, __boost) \
_cnd_wake(__self, true, __boost)


// Blocks the caller until the condition variable has received a signal. Note
// that this wait is not interrupted by aborting signals (SIG_FORCE_QUIT). Use
// cnd_wait_abortable() for waits that may block a system call indefinitely.
extern errno_t cnd_wait(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx);

// Same as cnd_wait() but the wait is aborted if an aborting signal is pending
// or arrives while the caller is waiting. Returns EABORTED in this case and
// EOK otherwise. The mutex is held by the caller on return in both cases. The
// caller should return from its system call with the EABORTED error. The
// system call epilog then relinquishes the vcpu or terminates the process.
extern errno_t cnd_wait_abortable(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx);

// Same as cnd_timedwait() but the wait is aborted like cnd_wait_abortable()
// does. Returns EABORTED if aborted, ETIMEDOUT if the deadline has passed and
// EOK otherwise. An abort takes precedence over a timeout.
extern errno_t cnd_timedwait_abortable(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx, const nanotime_t* _Nonnull deadline);

// Version of Wait() with an absolute timeout.
extern errno_t cnd_timedwait(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx, const nanotime_t* _Nonnull deadline);


// Wakes up one or all waiters on the condition variable. 'pri_boost' is the QoS
// priority boost that should be applied to the vps that are waiting on the
// condition variable. This should be in the range [0...VCPU_PRI_COUNT-1].
extern void _cnd_wake(cnd_t* _Nonnull self, bool broadcast, int pri_boost);

#endif /* _CND_H */
