// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "dispatch_priv.h"
#include <errno.h>
#include <stdlib.h>
#include <time.h>
#include <serena/signal.h>
#include <serena/vcpu_acquire.h>


static bool _dispatch_worker_acquire_vcpu(dispatch_worker_t _Nonnull self)
{
    dispatch_t owner = self->owner;
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    vcpu_attr_setqos(&attr, owner->attr.qos, owner->attr.priority);
    vcpu_attr_setgroupid(&attr, owner->group_id);
    vcpu_attr_setsuspended(&attr, true);
    if (owner->attr.stackSize > 0) {
        attr.stack_size = owner->attr.stackSize;
    }

    self->allow_relinquish = !_dispatch_is_fixed_concurrency(owner);
    self->vcpu = vcpu_acquire((vcpu_func_t)_dispatch_worker_run, self, &attr);
    if (self->vcpu) {
        self->id = vcpu_id(self->vcpu);

        vcpu_resume(self->vcpu);
        return true;
    }

    return false;
}

static void _dispatch_worker_adopt_main_vcpu(dispatch_worker_t _Nonnull self)
{
    //XXX not allowing the main vcpu to relinquish for now. Should revisit in the future and enable this
    self->allow_relinquish = false;
    self->vcpu = vcpu_main();
    self->id = vcpu_id(self->vcpu);
}


dispatch_worker_t _Nullable _dispatch_worker_create(dispatch_t _Nonnull owner, int adoption)
{
    dispatch_worker_t self = calloc(1, sizeof(struct dispatch_worker));

    if (self) {
        self->owner = owner;
        self->adoption = adoption;
        // A new worker must also listen to the signals for which signal
        // monitors are already armed
        self->hotsigs = sig_bit(_SIG_DISPATCH) | _dispatch_armed_sigs(owner);
        self->is_starting = true;


        switch (adoption) {
            case _DISPATCH_ACQUIRE_VCPU:
                if (!_dispatch_worker_acquire_vcpu(self)) {
                    free(self);
                    return NULL;
                }
                break;

            case _DISPATCH_ADOPT_MAIN_VCPU:
                _dispatch_worker_adopt_main_vcpu(self);
                break;

            default:
                abort();
        }
    }

    return self;
}

void _dispatch_worker_destroy(dispatch_worker_t _Nullable self)
{
    if (self) {
        self->owner = NULL;
        // vcpu is relinquished by _dispatch_relinquish_worker()
        free(self);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: SPI

void _dispatch_worker_wakeup(dispatch_worker_t _Nonnull _Locked self)
{
    sig_send(SIG_TARGET_VCPU, self->id, _SIG_DISPATCH);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Work Loop

// Waits for a signal or an event. Drops the dispatcher lock while waiting. Queues the
// items for the signals and the event that were received. Returns 0 on success and an
// error code otherwise.
static int _wait_for_work(dispatch_worker_t _Nonnull _Locked self, int flags, const nanotime_t* _Nonnull deadline)
{
    dispatch_t q = self->owner;
    const int monitor = q->monitor;
    const sigset_t hotsigs = self->hotsigs;
    sigset_t sigs = 0;
    evm_event_t evt;
    int r;

    // A submitter wakes us up by clearing 'is_idle' and sending us
    // _SIG_DISPATCH. The signal stays pending if it arrives before we
    // enter the wait, so the wakeup can not get lost.
    self->is_idle = true;
    mtx_unlock(&q->mutex);
    if (monitor == -1) {
        r = sig_wait(hotsigs, flags, deadline, &sigs);
    }
    else {
        // Take a single event only. Another worker may be able to handle the next one
        // while we're still busy with this one
        r = evm_wait(monitor, &evt, 1, hotsigs, &sigs, flags, deadline);
    }
    const int err = (r >= 0) ? 0 : errno;
    mtx_lock(&q->mutex);
    self->is_idle = false;

    if (err == 0) {
        int count = _dispatch_submit_items_for_signals(q, sigs & ~sig_bit(_SIG_DISPATCH));

        if (r > 0) {
            count += _dispatch_submit_item_for_event(q, &evt);
        }
        if (q->state == _DISPATCHER_STATE_ACTIVE) {
            _dispatch_share_items(q, count);
        }
    }

    return err;
}

// Picks up signals that have arrived after the last wait. They would be lost if the
// worker relinquishes itself. Returns true if there are any.
static bool _take_pending_signals(dispatch_worker_t _Nonnull _Locked self)
{
    sigset_t sigs;

    if (sig_wait(self->hotsigs, 0, &NANOTIME_ZERO, &sigs) != 0) {
        return false;
    }

    (void)_dispatch_submit_items_for_signals(self->owner, sigs & ~sig_bit(_SIG_DISPATCH));
    return true;
}

static void _wait_for_resume(dispatch_worker_t _Nonnull _Locked self)
{
    dispatch_t q = self->owner;
    sigset_t sigs = 0;

    self->is_suspended = true;
    cnd_broadcast(&q->cond);

    // Only wait for signals. Events stay in the event monitor until the resume
    while (q->state == _DISPATCHER_STATE_SUSPENDING || q->state == _DISPATCHER_STATE_SUSPENDED) {
        mtx_unlock(&q->mutex);
        const int r = sig_wait(self->hotsigs, 0, &NANOTIME_INF, &sigs);
        mtx_lock(&q->mutex);

        // sig_wait() consumed the signals. Queue the signal monitors now so that
        // the signals aren't lost. They execute after the resume
        if (r == 0) {
            (void)_dispatch_submit_items_for_signals(q, sigs & ~sig_bit(_SIG_DISPATCH));
        }
    }

    self->is_suspended = false;
}

static bool _should_relinquish(dispatch_worker_t _Nonnull _Locked self)
{
    if (!self->allow_relinquish) {
        return false;
    }


    dispatch_t q = self->owner;
    const int has_armed_sigs = (self->hotsigs & ~sig_bit(_SIG_DISPATCH)) != 0;
    const int has_armed_timers = q->timers.first != NULL;
    const int has_sources = !deque_empty(&q->sources);

    // Somebody has to wait for events while the other workers are busy
    if (q->armed_source_count > 0 && !_dispatch_has_waiting_worker(q)) {
        return false;
    }

    if (!has_armed_sigs && !has_armed_timers && !has_sources && q->worker_count > q->attr.minConcurrency) {
        return true;
    }

    // Keep at least one worker alive if signal handlers, timers or sources are armed
    if ((has_armed_sigs || has_armed_timers || has_sources) && q->worker_count > q->attr.minConcurrency && q->worker_count > 1) {
        return true;
    }

    return false;
}

// Get more work for the caller. Returns 0 if work is available and != 0 if
// there is no more work and the worker should relinquish itself. 
static int _get_next_work(dispatch_worker_t _Nonnull _Locked self)
{
    dispatch_t q = self->owner;
    bool mayRelinquish = false;
    nanotime_t now, deadline;
    int flags;

    self->is_starting = false;

    for (;;) {
        // Don't pick up any work while the dispatcher is suspending or suspended
        if (q->state == _DISPATCHER_STATE_SUSPENDING || q->state == _DISPATCHER_STATE_SUSPENDED) {
            _wait_for_resume(self);
        }


        // Grab the first timer that's due. We give preference to timers because
        // they are tied to a specific deadline time while immediate work items
        // do not guarantee that they will execute at a specific time. So it's
        // acceptable to push them back on the timeline.
        dispatch_timer_t tp = (dispatch_timer_t)q->timers.first;
        if (tp) {
            clock_time(CLOCK_MONOTONIC, &now);

            if (nanotime_le(&tp->deadline, &now)) {
                _queue_remove_first(&q->timers);
                self->current_item = tp->item;
                self->current_timer = tp;

                return 0;
            }
        }


        // Next grab the first work item from the shared work queue
        dispatch_item_t ip = (dispatch_item_t)q->work_queue.first;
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
            if (_take_pending_signals(self)) {
                mayRelinquish = false;
                continue;
            }
            return 1;
        }


        // Compute a deadline for the wait. We do not wait if the deadline
        // is equal to the current time or it's in the past
        if (q->timers.first) {
            deadline = ((dispatch_timer_t)q->timers.first)->deadline;
            flags = TIMER_ABSTIME;
        }
        else if (self->allow_relinquish) {
            nanotime_from_sec(&deadline, 5);
            flags = 0;
        }
        else {
            deadline = NANOTIME_INF;
            flags = TIMER_ABSTIME;
        }


        // Wait for work. This drops the queue lock while we're waiting. This
        // call may return with a ETIMEDOUT error. This is fine. Either some
        // new work has arrived in the meantime or if not then we are free
        // to relinquish the VP since it hasn't done anything useful for a
        // longer time.
        const int err = _wait_for_work(self, flags, &deadline);

        // 'mayRelinquish' only takes effect if the work queue is still empty
        // in the next iteration
        if (err == ETIMEDOUT && _should_relinquish(self)) {
            mayRelinquish = true;
        }
    }
}

void _dispatch_worker_run(dispatch_worker_t _Nonnull self)
{
    dispatch_t q = self->owner;

    vcpu_setspecific(__os_dispatch_key, self);

    mtx_lock(&q->mutex);

    while (!_get_next_work(self)) {
        dispatch_item_t ip = self->current_item;

        ip->state = DISPATCH_STATE_EXECUTING;
        _dispatch_ensure_waiting_worker(q);
        mtx_unlock(&q->mutex);


        ip->func(ip);


        mtx_lock(&q->mutex);
        switch (ip->type) {
            case _DISPATCH_TYPE_USER_ITEM:
            case _DISPATCH_TYPE_CONV_ITEM:
                _dispatch_retire_item(q, ip);
                break;

            case _DISPATCH_TYPE_USER_SIGNAL_ITEM:
            case _DISPATCH_TYPE_CONV_SIGNAL_ITEM:
                if ((ip->flags & _DISPATCH_ITEM_FLAG_REPEATING) != 0
                    && (ip->flags & _DISPATCH_ITEM_FLAG_CANCELLED) == 0) {
                    if (!_dispatch_rearm_signal_item(q, ip)) {
                        _dispatch_retire_signal_item(q, ip);
                    }
                }
                else {
                    _dispatch_retire_signal_item(q, ip);
                }
                break;

            case _DISPATCH_TYPE_USER_SOURCE_ITEM:
            case _DISPATCH_TYPE_CONV_SOURCE_ITEM:
                if ((ip->flags & _DISPATCH_ITEM_FLAG_CANCELLED) != 0
                    || !_dispatch_rearm_source_item(q, ip)) {
                    _dispatch_retire_source_item(q, ip);
                }
                break;

            case _DISPATCH_TYPE_USER_TIMER:
            case _DISPATCH_TYPE_CONV_TIMER:
                // Don't rearm a repeating timer once termination has started
                // because it would keep the worker (and thus the termination)
                // going forever
                if ((ip->flags & _DISPATCH_ITEM_FLAG_REPEATING) != 0
                    && (ip->flags & _DISPATCH_ITEM_FLAG_CANCELLED) == 0
                    && q->state < _DISPATCHER_STATE_TERMINATING) {
                    _dispatch_rearm_timer(q, self->current_timer);
                }
                else {
                    _dispatch_retire_timer(q, self->current_timer);
                }
                break;

            default:
                abort();
        }

        self->current_item = NULL;
        self->current_timer = NULL;
    }

    // Takes care of unlocking 'mp'
    _dispatch_relinquish_worker(q, self);
}
