//
//  cnd.c
//  kernel
//
//  Created by Dietmar Planitzer on 4/7/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include "cnd.h"
#include "sched.h"
#include <assert.h>
#include <hal/sched.h>
#include <kern/sigset.h>
#include "vcpu.h"


void cnd_init(cnd_t* _Nonnull self)
{
    wq_init(&self->wq);
}

void cnd_deinit(cnd_t* _Nonnull self)
{
    assert(wq_deinit(&self->wq) == EOK);
}

void _cnd_wake(cnd_t* _Nonnull self, bool broadcast, int pri_boost)
{
    const int flags = (broadcast) ? WAKEUP_ALL : WAKEUP_ONE;
    
    // We do a WAKEUP_NO_IMMED_CSW here because we are currently holding the
    // mutex and thus the other guy would not be able to grab the mutex and all
    // we would end up doing is a useless CSW from us to the other guy and the
    // other guy then has to CSW back to us when it tries to take the mutex that
    // we are still holding.
    wq_wakeup(&self->wq, flags | WAKEUP_NO_IMMED_CSW, pri_boost);
}

errno_t cnd_wait(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx)
{
    // Note that we have to unlock the mutex and enter the wait state atomically.
    // This is crucially important to ensure that we can not miss a wakeup.
    // Assuming that unlocking the mutex and entering the wait wouldn't be
    // atomic, then a wakeup miss could happen like this:
    // P -> producer
    // C -> consumer
    // - consumer holds the mutex
    // - consumer unlocks the mutex
    // -- producer grabs the mutex
    // -- producer does a broadcast()
    // -- producer drops the mutex
    // - consumer enters the wait state
    // --> consumer is now stuck because it missed the broadcast() since it no
    // longer held the mutex but hadn't entered the wait state yet. The producer
    // was able to sneak in between and do a broadcast() before the consumer was
    // ready to receive it.
    const errno_t err = mtx_unlock_then_wait(mtx, &self->wq, TICKS_MAX);
    mtx_lock(mtx);

    return err;
}

static errno_t _cnd_wait_abortable(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx, ticks_t deadline)
{
    decl_try_err();
    vcpu_t vp = vcpu_current();

    // Preemption (and thus IRQs) stays disabled from the abort check until we
    // have entered the wait state. This guarantees that an aborting signal
    // which arrives after the check finds us on the wait queue with 'wait_sigs'
    // set and thus wakes us up.
    const int sps = preempt_disable();

    if (vcpu_testabort_np() == EABORTED) {
        preempt_restore(sps);
        return EABORTED;
    }

    vp->wait_sigs = SIGSET_ABORTS;
    err = mtx_unlock_then_wait(mtx, &self->wq, deadline);
    vp->wait_sigs = 0;

    // An abort takes precedence over a timeout
    if (vcpu_testabort_np() == EABORTED) {
        err = EABORTED;
    }
    preempt_restore(sps);

    mtx_lock(mtx);

    return err;
}

errno_t cnd_wait_abortable(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx)
{
    return _cnd_wait_abortable(self, mtx, TICKS_MAX);
}

errno_t cnd_timedwait_abortable(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx, const nanotime_t* _Nonnull wtp)
{
    return _cnd_wait_abortable(self, mtx, wq_calc_deadline(g_mono_clock, TIMER_ABSTIME, wtp));
}

errno_t cnd_timedwait(cnd_t* _Nonnull self, mtx_t* _Nonnull mtx, const nanotime_t* _Nonnull wtp)
{
    const ticks_t deadline = wq_calc_deadline(g_mono_clock, TIMER_ABSTIME, wtp);
    const errno_t err = mtx_unlock_then_wait(mtx, &self->wq, deadline);
    
    mtx_lock(mtx);
    
    return err;
}
