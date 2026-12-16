//
//  dispatch_signal.c
//  libdispatch
//
//  Created by Dietmar Planitzer on 9/21/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "dispatch_priv.h"
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <serena/signal.h>


static void _dispatch_enable_signal(dispatch_t _Nonnull _Locked self, int signo, bool enable)
{
    deque_for_each(&self->workers, struct dispatch_worker, it,
        if (enable) {
            it->hotsigs |= sig_bit(signo);
        }
        else {
            it->hotsigs &= ~sig_bit(signo);
        }
    )


    // Notify all workers so that they can pick up the new hotsigs set.
    _dispatch_wakeup_all_workers(self);
}

// Removes the signal monitor 'item' from its signal trap (idle state) or from
// the work queue of a worker (scheduled state) and retires it.
void _dispatch_withdraw_signal_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item)
{
    const int signo = item->subtype;
    dispatch_item_t pip = NULL;
    bool hasIt = false;

    if (self->sigtraps == NULL) {
        return;
    }


    // Idle: waiting in the signal trap for the next signal
    dispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

    queue_for_each(&stp->monitors, struct dispatch_item, it,
        if (it == item) {
            queue_remove(&stp->monitors, (pip) ? &pip->qe : NULL, &it->qe);
            hasIt = true;
            break;
        }

        pip = it;
    )


    // Scheduled: the signal has arrived and the item is queued on a worker
    if (!hasIt) {
        deque_for_each(&self->workers, struct dispatch_worker, it,
            if (_dispatch_worker_withdraw_item(it, item)) {
                hasIt = true;
                break;
            }
        )
    }


    if (hasIt) {
        _dispatch_retire_signal_item(self, item);
    }
}

// Retires the signal monitor 'item'.
void _dispatch_retire_signal_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item)
{
    const int signo = item->subtype;

    _dispatch_retire_item(self, item);

    // The count is already 0 if the signal traps have been drained
    if (self->sigtraps) {
        dispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

        if (stp->count > 0) {
            stp->count--;
            if (stp->count == 0) {
                _dispatch_enable_signal(self, signo, false);
            }
        }
    }
}

// Rearms 'item' in the sense that it is moved back to idle state and the signal
// trap so that it can be submitted again when the next signal comes in. Returns
// false if the item can not be rearmed because the dispatcher is terminating.
bool _dispatch_rearm_signal_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    if (self->sigtraps && self->state < _DISPATCHER_STATE_TERMINATING) {
        dispatch_sigtrap_t stp = &self->sigtraps[item->subtype - 1];

        item->state = DISPATCH_STATE_IDLE;
        item->qe = QUEUE_NODE_INIT;

        queue_add_last(&stp->monitors, &item->qe);
        return true;
    }
    else {
        return false;
    }
}

static int _dispatch_item_on_signal(dispatch_t _Nonnull _Locked self, int signo, dispatch_item_t _Nonnull item)
{
    // Ensure that there's at least one worker alive
    if (_dispatch_ensure_worker_capacity(self, _DISPATCH_EWC_TIMER) != 0) {
        return -1;
    }


    if (self->sigtraps == NULL) {
        //XXX allocate in a smarter way: eg organize sigset in quarters, calc
        //XXX what's the highest quarter we need and only allocate up to this
        //XXX quarter.
        self->sigtraps = calloc(SIG_MAX, sizeof(struct dispatch_sigtrap));
        if (self->sigtraps == NULL) {
            return -1;
        }
    }

    item->qe = QUEUE_NODE_INIT;
    item->type = _DISPATCH_TYPE_USER_SIGNAL_ITEM;
    item->subtype = (uint8_t)signo;
    item->flags = _DISPATCH_ITEM_FLAG_REPEATING;
    item->state = DISPATCH_STATE_IDLE;

    dispatch_sigtrap_t stp = &self->sigtraps[signo - 1];
    queue_add_last(&stp->monitors, &item->qe);
    stp->count++;

    if (stp->count == 1) {
        _dispatch_enable_signal(self, signo, true);
    }

    return 0;
}

// Retires all signal monitors that are waiting in a signal trap in cancelled
// state and disarms all signals.
void _dispatch_drain_signal_items(dispatch_t _Nonnull _Locked self)
{
    if (self->sigtraps == NULL) {
        return;
    }

    for (int signo = SIG_MIN; signo <= SIG_MAX; signo++) {
        dispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

        while (!queue_empty(&stp->monitors)) {
            dispatch_item_t item = (dispatch_item_t)queue_remove_first(&stp->monitors);

            item->flags |= _DISPATCH_ITEM_FLAG_CANCELLED;
            _dispatch_retire_item(self, item);
        }

        if (stp->count > 0) {
            stp->count = 0;
            _dispatch_enable_signal(self, signo, false);
        }
    }
}

// Returns the set of signals for which at least one signal monitor is armed.
sigset_t _dispatch_armed_sigs(dispatch_t _Nonnull _Locked self)
{
    sigset_t sigs = 0;

    if (self->sigtraps) {
        for (int signo = SIG_MIN; signo <= SIG_MAX; signo++) {
            if (self->sigtraps[signo - 1].count > 0) {
                sigs |= sig_bit(signo);
            }
        }
    }

    return sigs;
}

void _dispatch_submit_items_for_signal(dispatch_t _Nonnull _Locked self, int signo, dispatch_worker_t _Nonnull worker)
{
    if (self->sigtraps) {
        dispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

        while (stp->monitors.first) {
            dispatch_item_t item = (dispatch_item_t)queue_remove_first(&stp->monitors);

            item->qe = QUEUE_NODE_INIT;
            item->state = DISPATCH_STATE_SCHEDULED;
            item->flags &= ~_DISPATCH_ITEM_FLAG_CANCELLED;

            // No need to wakeup ourselves. This function is called from the worker
            // 'worker' and we know we're already awake.
            _dispatch_worker_submit(worker, item, false);
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: API

static sigset_t _SIGSET_NOSENDMON = sig_bit(_SIG_DISPATCH) | sig_bit(SIG_FORCE_QUIT) | sig_bit(SIG_URGENT) | sig_bit(SIG_FORCE_STOP);

int dispatch_item_on_signal(dispatch_t _Nonnull self, int signo, dispatch_item_t _Nonnull item)
{
    int r = -1;

    if (signo < SIG_MIN || signo > SIG_MAX || (_SIGSET_NOSENDMON & sig_bit(signo)) != 0 || item->func == NULL) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    // The item must not be scheduled, executing or already armed as a signal
    // monitor (a monitor waits for its signal in idle state)
    if (item->state == DISPATCH_STATE_SCHEDULED || item->state == DISPATCH_STATE_EXECUTING
        || (item->state == DISPATCH_STATE_IDLE && item->type == _DISPATCH_TYPE_USER_SIGNAL_ITEM)) {
        errno = EBUSY;
    }
    else if (_dispatch_isactive(self)) {
        r = _dispatch_item_on_signal(self, signo, item);
    }
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_alloc_signal(dispatch_t _Nonnull self, int signo)
{
    int r = -1;

    mtx_lock(&self->mutex);
    if (signo <= 0) {
        // Allocate the first lowest priority USR signal available
        for (int i = SIG_USER_MAX; i >= SIG_USER_MIN; i--) {
            sigset_t sigbit = sig_bit(i);

            if ((self->alloced_sigs & sigbit) == 0) {
                self->alloced_sigs |= sigbit;
                r = i;
                break;
            }
        }
        if (r == -1) {
            errno = EBUSY;
        }
    }
    else if (signo >= SIG_USER_MIN && signo <= SIG_USER_MAX) {
        // Allocate the specific USR signal 'signo'
        const sigset_t sigbit = sig_bit(signo);

        if ((self->alloced_sigs & sigbit) == 0) {
            self->alloced_sigs |= sigbit;
            r = signo;
        }
        else {
            errno = EBUSY;
        }
    }
    else {
        errno = EINVAL;
    }
    mtx_unlock(&self->mutex);

    return r;
}

void dispatch_free_signal(dispatch_t _Nonnull self, int signo)
{
    mtx_lock(&self->mutex);
    // _SIG_DISPATCH is reserved for the dispatcher's internal use
    if (signo >= SIG_USER_MIN && signo <= SIG_USER_MAX && signo != _SIG_DISPATCH) {
        self->alloced_sigs &= ~sig_bit(signo);
    }
    mtx_unlock(&self->mutex);
}

vcpuid_t dispatch_signal_target(dispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);
    const id_t id = self->group_id;
    mtx_unlock(&self->mutex);

    return id;
}

static int _dispatch_send_signal(dispatch_t _Nonnull self, int signo, bool broadcast)
{
    vcpuid_t id;
    int r, target;

    if (signo < SIG_MIN || signo > SIG_MAX || (_SIGSET_NOSENDMON & sig_bit(signo)) != 0) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    if (self->attr.maxConcurrency == 1 && self->workers.first) {
        id = ((dispatch_worker_t)self->workers.first)->id;
        target = SIG_TARGET_VCPU;
    }
    else {
        id = self->group_id;
        target = (broadcast) ? SIG_TARGET_VCPU_GROUP : SIG_TARGET_VCPU_GROUP_ASAM;
    }

    r = sig_send(target, id, signo);
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_send_signal(dispatch_t _Nonnull self, int signo)
{
    return _dispatch_send_signal(self, signo, false);
}

int dispatch_broadcast_signal(dispatch_t _Nonnull self, int signo)
{
    return _dispatch_send_signal(self, signo, true);
}
