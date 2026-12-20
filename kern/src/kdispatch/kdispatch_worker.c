//
//  kdispatch_worker.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/10/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "kdispatch_priv.h"
#include <process/kerneld.h>


static errno_t _kdispatch_worker_acquire_vcpu(kdispatch_worker_t _Nonnull self)
{
    decl_try_err();
    kdispatch_t owner = self->owner;

    vcpu_attr_t attr;
    attr.version = sizeof(vcpu_attr_t);
    attr.stack_size = 0;
    // Workers are in the dispatcher's vcpu group so that a signal sent to the
    // kdispatch_signal_target() group reaches them
    attr.group_id = owner->group_id;
    attr.policy.version = sizeof(vcpu_policy_t);
    attr.policy.qos.grade = owner->attr.qos;
    attr.policy.qos.priority = owner->attr.priority;
    attr.flags = 0;

    err = Process_AcquireVirtualProcessor(gKernelProcess, (vcpu_func_t)_kdispatch_worker_run, self, &attr, 0, &self->vcpu, NULL);
    if (err == EOK) {

        vcpu_resume(self->vcpu, false);
        return EOK;
    }

    return err;
}


errno_t _kdispatch_worker_create(kdispatch_t _Nonnull owner, kdispatch_worker_t _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    kdispatch_worker_t self = NULL;
    
    try(kalloc_cleared(sizeof(struct kdispatch_worker), (void**)&self));

    self->owner = owner;
    // A new worker must also listen to the signals for which signal monitors
    // are already armed
    self->hotsigs = sig_bit(_SIG_DISPATCH) | _kdispatch_armed_sigs(owner);
    self->allow_relinquish = !_dispatch_is_fixed_concurrency(owner);

    wq_init(&self->wq);
    try(_kdispatch_worker_acquire_vcpu(self));

catch:
    if (err != EOK) {
        kfree(self);
        self = NULL;
    }
    *pOutSelf = self;

    return err;
}

void _kdispatch_worker_destroy(kdispatch_worker_t _Nullable self)
{
    if (self) {
        self->owner = NULL;
        // vcpu is relinquished by _kdispatch_relinquish_worker()
        kfree(self);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: SPI

void _kdispatch_worker_wakeup(kdispatch_worker_t _Nonnull _Locked self)
{
    vcpu_send_signal(self->vcpu, _SIG_DISPATCH);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Work Loop

static void _wait_for_resume(kdispatch_worker_t _Nonnull _Locked self)
{
    kdispatch_t q = self->owner;
    int signo = 0;

    self->is_suspended = true;
    cnd_broadcast(&q->cond);

    while (q->state == _DISPATCHER_STATE_SUSPENDING || q->state == _DISPATCHER_STATE_SUSPENDED) {
        mtx_unlock(&q->mutex);
        const errno_t err = vcpu_sigwait(&self->wq, &self->hotsigs, 0, TICKS_MAX, &signo);
        mtx_lock(&q->mutex);

        // vcpu_sigwait() consumed the signal. Queue the signal monitors now so
        // that the signal isn't lost. They execute after the resume
        if (err == EOK && signo != _SIG_DISPATCH && q->sigtraps) {
            _kdispatch_submit_items_for_signal(q, signo);
        }
    }

    self->is_suspended = false;
}

static bool _should_relinquish(kdispatch_worker_t _Nonnull _Locked self)
{
    if (!self->allow_relinquish) {
        return false;
    }


    kdispatch_t q = self->owner;
    const int has_armed_sigs = (self->hotsigs & ~sig_bit(_SIG_DISPATCH)) != 0;
    const int has_armed_timers = q->timers.first != NULL;

    if (!has_armed_sigs && !has_armed_timers && q->worker_count > q->attr.minConcurrency) {
        return true;
    }

    // Keep at least one worker alive if signal handlers or timers are armed
    if ((has_armed_sigs || has_armed_timers) && q->worker_count > q->attr.minConcurrency && q->worker_count > 1) {
        return true;
    }

    return false;
}

// Get more work for the caller. Returns 0 if work is available and != 0 if
// there is no more work and the worker should relinquish itself. 
static int _get_next_work(kdispatch_worker_t _Nonnull _Locked self)
{
    kdispatch_t q = self->owner;
    bool mayRelinquish = false;
    nanotime_t now, timeout;
    int flags, signo = _SIG_DISPATCH;

    for (;;) {
        // Don't pick up any work while the dispatcher is suspending or suspended
        if (q->state == _DISPATCHER_STATE_SUSPENDING || q->state == _DISPATCHER_STATE_SUSPENDED) {
            _wait_for_resume(self);
        }


        // Grab the first timer that's due. We give preference to timers because
        // they are tied to a specific deadline time while immediate work items
        // do not guarantee that they will execute at a specific time. So it's
        // acceptable to push them back on the timeline.
        kdispatch_timer_t tp = (kdispatch_timer_t)q->timers.first;
        if (tp) {
            clock_gettime(g_mono_clock, &now);

            if (nanotime_le(&tp->deadline, &now)) {
                _queue_remove_first(&q->timers);
                self->current_item = tp->item;
                self->current_timer = tp;

                return 0;
            }
        }


        // Next grab the first work item from the shared work queue
        kdispatch_item_t ip = (kdispatch_item_t)q->work_queue.first;
        if (ip) {
            _queue_remove_first(&q->work_queue);
            self->current_item = ip;
            self->current_timer = NULL;

            return 0;
        }


        // The work queue is empty at this point. All pending items have been
        // executed (or cancelled) if we are terminating
        if (q->state >= _DISPATCHER_STATE_TERMINATING) {
            return 1;
        }
        if (mayRelinquish) {
            return 1;
        }


        // Compute a deadline for the wait. We do not wait if the deadline
        // is equal to the current time or it's in the past
        if (q->timers.first) {
            timeout = ((kdispatch_timer_t)q->timers.first)->deadline;
            flags = TIMER_ABSTIME;
        }
        else if (self->allow_relinquish) {
            nanotime_from_sec(&timeout, 5);
            flags = 0;
        }
        else {
            timeout = NANOTIME_INF;
            flags = TIMER_ABSTIME;
        }


        // Wait for work. This drops the queue lock while we're waiting. This
        // call may return with a ETIMEDOUT error. This is fine. Either some
        // new work has arrived in the meantime or if not then we are free
        // to relinquish the VP since it hasn't done anything useful for a
        // longer time.
        // A submitter wakes us up by clearing 'is_idle' and sending us
        // _SIG_DISPATCH. The signal stays pending if it arrives before we
        // enter the wait, so the wakeup can not get lost.
        self->is_idle = true;
        mtx_unlock(&q->mutex);
        const ticks_t deadline = wq_calc_deadline(g_mono_clock, flags, &timeout);
        // 'flags' are timer flags. They are not meaningful to vcpu_sigwait()
        const errno_t err = vcpu_sigwait(&self->wq, &self->hotsigs, 0, deadline, &signo);
        mtx_lock(&q->mutex);
        self->is_idle = false;

        // 'mayRelinquish' only takes effect if the work queue is still empty
        // in the next iteration
        if (err == ETIMEDOUT && _should_relinquish(self)) {
            mayRelinquish = true;
        }

        if (err == EOK && signo != _SIG_DISPATCH && q->sigtraps) {
            _kdispatch_submit_items_for_signal(q, signo);
        }
    }
}

void _kdispatch_worker_run(kdispatch_worker_t _Nonnull self)
{
    kdispatch_t q = self->owner;

    mtx_lock(&q->mutex);
    vcpu_current()->dispatch_worker = self;

    while (!_get_next_work(self)) {
        kdispatch_item_t ip = self->current_item;

        ip->state = KDISPATCH_STATE_EXECUTING;
        mtx_unlock(&q->mutex);


        ip->func(ip);


        mtx_lock(&q->mutex);
        switch (ip->type) {
            case _KDISPATCH_TYPE_USER_ITEM:
            case _KDISPATCH_TYPE_CONV_ITEM:
                _kdispatch_retire_item(q, ip);
                break;

            case _KDISPATCH_TYPE_USER_SIGNAL_ITEM:
                if ((ip->flags & _KDISPATCH_ITEM_FLAG_REPEATING) != 0
                    && (ip->flags & _KDISPATCH_ITEM_FLAG_CANCELLED) == 0) {
                    if (!_kdispatch_rearm_signal_item(q, ip)) {
                        _kdispatch_retire_signal_item(q, ip);
                    }
                }
                else {
                    _kdispatch_retire_signal_item(q, ip);
                }
                break;

            case _KDISPATCH_TYPE_USER_TIMER:
            case _KDISPATCH_TYPE_CONV_TIMER:
                // Don't rearm a repeating timer once termination has started.
                // The workers exit without looking at the timer queue and the
                // timer and its item would never be retired
                if ((ip->flags & _KDISPATCH_ITEM_FLAG_REPEATING) != 0
                    && (ip->flags & _KDISPATCH_ITEM_FLAG_CANCELLED) == 0
                    && q->state < _DISPATCHER_STATE_TERMINATING) {
                    _kdispatch_rearm_timer(q, self->current_timer);
                }
                else {
                    _kdispatch_retire_timer(q, self->current_timer);
                }
                break;
            
            default:
                abort();
        }

        self->current_item = NULL;
        self->current_timer = NULL;
    }

    // Takes care of unlocking 'mp'
    _kdispatch_relinquish_worker(q, self);
}
