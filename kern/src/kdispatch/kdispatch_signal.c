//
//  kdispatch_signal.c
//  kernel
//
//  Created by Dietmar Planitzer on 9/21/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "kdispatch_priv.h"


static void _kdispatch_enable_signal(kdispatch_t _Nonnull _Locked self, int signo, bool enable)
{
    deque_for_each(&self->workers, struct kdispatch_worker, it,
        if (enable) {
            it->hotsigs |= sig_bit(signo);
        }
        else {
            it->hotsigs &= ~sig_bit(signo);
        }
    )


    // Notify all workers so that they can pick up the new hotsigs set.
    _kdispatch_wakeup_all_workers(self);
}

// Removes the signal monitor 'item' from its signal trap (idle state) or from
// the work queue of a worker (scheduled state) and retires it.
void _kdispatch_withdraw_signal_item(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    const int signo = item->subtype;
    kdispatch_item_t pip = NULL;
    bool hasIt = false;

    if (self->sigtraps == NULL) {
        return;
    }


    // Idle: waiting in the signal trap for the next signal
    kdispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

    queue_for_each(&stp->monitors, struct kdispatch_item, it,
        if (it == item) {
            queue_remove(&stp->monitors, (pip) ? &pip->qe : NULL, &it->qe);
            hasIt = true;
            break;
        }

        pip = it;
    )


    // Scheduled: the signal has arrived and the item is queued on a worker
    if (!hasIt) {
        deque_for_each(&self->workers, struct kdispatch_worker, it,
            if (_kdispatch_worker_withdraw_item(it, item)) {
                hasIt = true;
                break;
            }
        )
    }


    if (hasIt) {
        _kdispatch_retire_signal_item(self, item);
    }
}

// Retires the signal monitor 'item'.
void _kdispatch_retire_signal_item(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    const int signo = item->subtype;

    _kdispatch_retire_item(self, item);

    // The count is already 0 if the signal traps have been drained
    if (self->sigtraps) {
        kdispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

        if (stp->count > 0) {
            stp->count--;
            if (stp->count == 0) {
                _kdispatch_enable_signal(self, signo, false);
            }
        }
    }
}

// Rearms 'item' in the sense that it is moved back to idle state and the signal
// trap so that it can be submitted again when the next signal comes in. Returns
// false if the item can not be rearmed because the dispatcher is terminating.
bool _kdispatch_rearm_signal_item(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    if (self->sigtraps && self->state < _DISPATCHER_STATE_TERMINATING) {
        kdispatch_sigtrap_t stp = &self->sigtraps[item->subtype - 1];

        item->state = KDISPATCH_STATE_IDLE;
        item->qe = QUEUE_NODE_INIT;

        queue_add_last(&stp->monitors, &item->qe);
        return true;
    }
    else {
        return false;
    }
}

static errno_t _kdispatch_item_on_signal(kdispatch_t _Nonnull _Locked self, int signo, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    // Ensure that there's at least one worker alive
    if ((err = _kdispatch_ensure_worker_capacity(self, _KDISPATCH_EWC_SIGNAL_ITEM)) != EOK) {
        return err;
    }


    if (self->sigtraps == NULL) {
        //XXX allocate in a smarter way: eg organize sigset in quarters, calc
        //XXX what's the highest quarter we need and only allocate up to this
        //XXX quarter.
        if ((err = kalloc_cleared(SIG_MAX * sizeof(struct kdispatch_sigtrap), (void**)&self->sigtraps)) != EOK) {
            return err;
        }
    }

    item->qe = QUEUE_NODE_INIT;
    item->type = _KDISPATCH_TYPE_USER_SIGNAL_ITEM;
    item->subtype = (uint8_t)signo;
    item->flags = _KDISPATCH_ITEM_FLAG_REPEATING;
    item->state = KDISPATCH_STATE_IDLE;

    kdispatch_sigtrap_t stp = &self->sigtraps[signo - 1];
    queue_add_last(&stp->monitors, &item->qe);
    stp->count++;

    if (stp->count == 1) {
        _kdispatch_enable_signal(self, signo, true);
    }

    return EOK;
}

// Retires all signal monitors that are waiting in a signal trap in cancelled
// state and disarms all signals.
void _kdispatch_drain_signal_items(kdispatch_t _Nonnull _Locked self)
{
    if (self->sigtraps == NULL) {
        return;
    }

    for (int signo = SIG_MIN; signo <= SIG_MAX; signo++) {
        kdispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

        while (!queue_empty(&stp->monitors)) {
            kdispatch_item_t item = (kdispatch_item_t)queue_remove_first(&stp->monitors);

            item->flags |= _KDISPATCH_ITEM_FLAG_CANCELLED;
            _kdispatch_retire_item(self, item);
        }

        if (stp->count > 0) {
            stp->count = 0;
            _kdispatch_enable_signal(self, signo, false);
        }
    }
}

// Returns the set of signals for which at least one signal monitor is armed.
sigset_t _kdispatch_armed_sigs(kdispatch_t _Nonnull _Locked self)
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

void _kdispatch_submit_items_for_signal(kdispatch_t _Nonnull _Locked self, int signo, kdispatch_worker_t _Nonnull worker)
{
    if (self->sigtraps) {
        kdispatch_sigtrap_t stp = &self->sigtraps[signo - 1];

        while (stp->monitors.first) {
            kdispatch_item_t item = (kdispatch_item_t)queue_remove_first(&stp->monitors);

            item->qe = QUEUE_NODE_INIT;
            item->state = KDISPATCH_STATE_SCHEDULED;
            item->flags &= ~_KDISPATCH_ITEM_FLAG_CANCELLED;

            // No need to wakeup ourselves. This function is called from the worker
            // 'worker' and we know we're already awake.
            _kdispatch_worker_submit(worker, item, false);
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: API

static sigset_t _SIGSET_NOSENDMON = sig_bit(_SIG_DISPATCH) | sig_bit(SIG_FORCE_QUIT) | sig_bit(SIG_URGENT) | sig_bit(SIG_FORCE_STOP);

errno_t kdispatch_item_on_signal(kdispatch_t _Nonnull self, int signo, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    if (signo < SIG_MIN || signo > SIG_MAX || (_SIGSET_NOSENDMON & sig_bit(signo)) != 0 || item->func == NULL) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->state >= _DISPATCHER_STATE_TERMINATING) {
        err = ETERMINATED;
    }
    else if (item->state == KDISPATCH_STATE_SCHEDULED || item->state == KDISPATCH_STATE_EXECUTING
        || (item->state == KDISPATCH_STATE_IDLE && item->type == _KDISPATCH_TYPE_USER_SIGNAL_ITEM)) {
        // The item must not be scheduled, executing or already armed as a
        // signal monitor (a monitor waits for its signal in idle state)
        err = EBUSY;
    }
    else {
        err = _kdispatch_item_on_signal(self, signo, item);
    }
    mtx_unlock(&self->mutex);
    return err;
}

int kdispatch_alloc_signal(kdispatch_t _Nonnull self, int signo)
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
    }
    else if (signo >= SIG_USER_MIN && signo <= SIG_USER_MAX) {
        // Allocate the specific USR signal 'signo'
        const sigset_t sigbit = sig_bit(signo);

        if ((self->alloced_sigs & sigbit) == 0) {
            self->alloced_sigs |= sigbit;
            r = signo;
        }
    }
    mtx_unlock(&self->mutex);

    return r;
}

void kdispatch_free_signal(kdispatch_t _Nonnull self, int signo)
{
    mtx_lock(&self->mutex);
    // _SIG_DISPATCH is reserved for the dispatcher's internal use
    if (signo >= SIG_USER_MIN && signo <= SIG_USER_MAX && signo != _SIG_DISPATCH) {
        self->alloced_sigs &= ~sig_bit(signo);
    }
    mtx_unlock(&self->mutex);
}

vcpuid_t kdispatch_signal_target(kdispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);
    const id_t id = self->group_id;
    mtx_unlock(&self->mutex);

    return id;
}

static errno_t _kdispatch_send_signal(kdispatch_t _Nonnull self, int signo, bool broadcast)
{
    decl_try_err();
    vcpuid_t id;
    int scope;

    if (signo < SIG_MIN || signo > SIG_MAX || (_SIGSET_NOSENDMON & sig_bit(signo)) != 0) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->attr.maxConcurrency == 1 && self->workers.first) {
        vcpu_send_signal(((kdispatch_worker_t)self->workers.first)->vcpu, signo);
    }
    else if (broadcast) {
        deque_for_each(&self->workers, struct kdispatch_worker, it,
            vcpu_send_signal(it->vcpu, signo);
        )
    }
    else {
        bool done = false;

        // 1. pass: pick a waiting vcpu
        deque_for_each(&self->workers, struct kdispatch_worker, it,
            if (it->vcpu->run_state == VCPU_STATE_WAITING) {
                vcpu_send_signal(it->vcpu, signo);
                done = true;
                break;
            }
        )

        // 2.pass pick any vcpu
        //XXX be smarter about this to spread the load
        if (!done && !deque_empty(&self->workers)) {
            vcpu_send_signal(((kdispatch_worker_t)self->workers.first)->vcpu, signo);
        }
    }

    mtx_unlock(&self->mutex);
    return EOK;
}

errno_t kdispatch_send_signal(kdispatch_t _Nonnull self, int signo)
{
    return _kdispatch_send_signal(self, signo, false);
}

errno_t kdispatch_broadcast_signal(kdispatch_t _Nonnull self, int signo)
{
    return _kdispatch_send_signal(self, signo, true);
}
