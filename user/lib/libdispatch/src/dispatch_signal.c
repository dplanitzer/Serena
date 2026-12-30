// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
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

// Looks at the signal monitors that are waiting for their signal
dispatch_item_t _Nullable _dispatch_find_signal_item(dispatch_t _Nonnull _Locked self, dispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    if (self->sigtraps) {
        for (int signo = SIG_MIN; signo <= SIG_MAX; signo++) {
            queue_for_each(&self->sigtraps[signo].monitors, struct dispatch_item, it,
                if (_dispatch_item_has_func(it, func, arg)) {
                    return it;
                }
            )
        }
    }

    return NULL;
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
    dispatch_sigtrap_t stp = &self->sigtraps[signo];

    queue_for_each(&stp->monitors, struct dispatch_item, it,
        if (it == item) {
            queue_remove(&stp->monitors, (pip) ? &pip->qe : NULL, &it->qe);
            hasIt = true;
            break;
        }

        pip = it;
    )


    // Scheduled: the signal has arrived and the item is on the work queue
    if (!hasIt) {
        hasIt = _dispatch_withdraw_item(self, item);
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
        dispatch_sigtrap_t stp = &self->sigtraps[signo];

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
        dispatch_sigtrap_t stp = &self->sigtraps[item->subtype];

        item->state = DISPATCH_STATE_IDLE;
        item->qe = QUEUE_NODE_INIT;

        queue_add_last(&stp->monitors, &item->qe);
        return true;
    }
    else {
        return false;
    }
}

static int _dispatch_item_on_signal(dispatch_t _Nonnull _Locked self, int signo, int itemType, int itemFlags, dispatch_item_t _Nonnull item)
{
    // Ensure that there's at least one worker alive
    if (_dispatch_ensure_worker_capacity(self, _DISPATCH_EWC_TIMER) != 0) {
        return -1;
    }


    if (self->sigtraps == NULL) {
        //XXX allocate in a smarter way: eg organize sigset in quarters, calc
        //XXX what's the highest quarter we need and only allocate up to this
        //XXX quarter.
        self->sigtraps = calloc(SIG_MAX + 1, sizeof(struct dispatch_sigtrap));
        if (self->sigtraps == NULL) {
            return -1;
        }
    }

    item->qe = QUEUE_NODE_INIT;
    item->type = itemType;
    item->subtype = (uint8_t)signo;
    item->flags = _DISPATCH_ITEM_FLAG_REPEATING | itemFlags;
    item->state = DISPATCH_STATE_IDLE;

    dispatch_sigtrap_t stp = &self->sigtraps[signo];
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
        dispatch_sigtrap_t stp = &self->sigtraps[signo];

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
            if (self->sigtraps[signo].count > 0) {
                sigs |= sig_bit(signo);
            }
        }
    }

    return sigs;
}

// Moves the signal monitors of all signals in 'sigs' from their signal traps to
// the work queue. The most important signal goes first. This function is called
// from the worker that received the signals. This worker is awake and will pick up
// the first item. Returns the number of items. See _dispatch_share_items()
int _dispatch_submit_items_for_signals(dispatch_t _Nonnull _Locked self, sigset_t sigs)
{
    int count = 0;

    if (self->sigtraps == NULL) {
        return 0;
    }

    for (int signo = SIG_MAX; sigs != 0; signo--) {
        const sigset_t sigbit = sig_bit(signo);

        if ((sigs & sigbit) != 0) {
            dispatch_sigtrap_t stp = &self->sigtraps[signo];

            while (stp->monitors.first) {
                dispatch_item_t item = (dispatch_item_t)queue_remove_first(&stp->monitors);

                _dispatch_enqueue_item(self, item);
                count++;
            }
            sigs &= ~sigbit;
        }
    }

    return count;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: API

int dispatch_item_on_signal(dispatch_t _Nonnull self, int signo, dispatch_item_t _Nonnull item)
{
    int r = -1;

    if (signo < SIG_MIN || signo > SIG_MAX || signo == _SIG_DISPATCH || item->func == NULL) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    if (_dispatch_item_isbusy(item)) {
        errno = EBUSY;
    }
    else if (_dispatch_isactive(self)) {
        r = _dispatch_item_on_signal(self, signo, _DISPATCH_TYPE_USER_SIGNAL_ITEM, 0, item);
    }
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_on_signal(dispatch_t _Nonnull self, int signo, dispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    int r = -1;

    if (signo < SIG_MIN || signo > SIG_MAX || signo == _SIG_DISPATCH || func == NULL) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    if (_dispatch_isactive(self)) {
        dispatch_item_t item = _dispatch_acquire_async_item(self, func, arg);

        if (item) {
            r = _dispatch_item_on_signal(self, signo, _DISPATCH_TYPE_CONV_SIGNAL_ITEM, _DISPATCH_ITEM_FLAG_CACHEABLE, item);
            if (r != 0) {
                _dispatch_cache_item(self, item);
            }
        }
    }
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_alloc_signal(dispatch_t _Nonnull self, int signo)
{
    int r = -1;

    mtx_lock(&self->mutex);
    if (signo < 0) {
        // Allocate the first lowest priority signal available
        for (int i = SIG_MIN; i <= SIG_MAX; i++) {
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
    else if (signo <= SIG_MAX) {
        // Allocate the specific signal 'signo'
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
    if (signo >= SIG_MIN && signo <= SIG_MAX && signo != _SIG_DISPATCH) {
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

    if (signo < SIG_MIN || signo > SIG_MAX || signo == _SIG_DISPATCH) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    dispatch_worker_t worker = NULL;

    if (!broadcast || self->attr.maxConcurrency == 1) {
        // Prefer a worker that is able to handle the signal right away
        worker = _dispatch_idle_worker(self);
        if (worker == NULL) {
            worker = (dispatch_worker_t)self->workers.first;
        }
    }

    if (worker) {
        if ((worker->hotsigs & sig_bit(signo)) != 0) {
            // The signal wakes it up. The next submit should pick a different worker
            worker->is_idle = false;
        }
        id = worker->id;
        target = SIG_TARGET_VCPU;
    }
    else {
        id = self->group_id;
        target = SIG_TARGET_VCPU_GROUP;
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
