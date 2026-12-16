//
//  kdispatch_timer.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/10/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "kdispatch_priv.h"


static void _kdispatch_queue_timer(kdispatch_t _Nonnull self, kdispatch_timer_t _Nonnull timer)
{
    kdispatch_timer_t ptp = NULL;
    kdispatch_timer_t ctp = (kdispatch_timer_t)self->timers.first;

    // Put the timer on the timer queue. The timer queue is sorted by absolute
    // timer fire time (ascending). Timers with the same fire time are added in
    // FIFO order.
    while (ctp) {
        if (nanotime_gt(&ctp->deadline, &timer->deadline)) {
            break;
        }
        
        ptp = ctp;
        ctp = (kdispatch_timer_t)ctp->timer_qe.next;
    }
    

    if (ptp) {
        queue_insert(&self->timers, &timer->timer_qe, &ptp->timer_qe);
    }
    else {
        _queue_add_first(&self->timers, &timer->timer_qe);
    }
}

static kdispatch_timer_t _Nullable _kdispatch_dequeue_timer_for_item(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    kdispatch_timer_t ptp = NULL;
    kdispatch_timer_t timer = NULL;

    queue_for_each(&self->timers, struct kdispatch_timer, it,
        if (it->item == item) {
            timer = it;
            break;
        }

        ptp = it;
    )


    if (timer) {
        if (ptp) {
            queue_remove(&self->timers, &ptp->timer_qe, &timer->timer_qe);
        }
        else {
            queue_remove_first(&self->timers);
        }
    }

    return timer;
}

kdispatch_timer_t _Nullable _kdispatch_find_timer(kdispatch_t _Nonnull self, kdispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    queue_for_each(&self->timers, struct kdispatch_timer, it,
        if (_kdispatch_item_has_func(it->item, func, arg)) {
             return it;
        }
    )

    return NULL;
}


void _kdispatch_retire_timer(kdispatch_t _Nonnull _Locked self, kdispatch_timer_t _Nonnull timer)
{
    kdispatch_item_t item = timer->item;

    timer->timer_qe = QUEUE_NODE_INIT;
    timer->item = NULL;

    if (self->timer_cache_count < _KDISPATCH_MAX_TIMER_CACHE_COUNT) {
        _queue_add_first(&self->timer_cache, &timer->timer_qe);
        self->timer_cache_count++;
    }
    else {
        kfree(timer);
    }


    _kdispatch_retire_item(self, item);
}

void _kdispatch_drain_timers(kdispatch_t _Nonnull _Locked self)
{
    while (!queue_empty(&self->timers)) {
        kdispatch_timer_t ctp = (kdispatch_timer_t)queue_remove_first(&self->timers);

        // The timer won't fire anymore: retire its item in cancelled state
        ctp->item->flags |= _KDISPATCH_ITEM_FLAG_CANCELLED;
        _kdispatch_retire_timer(self, ctp);
    }
}

// Removes 'item' from the timer queue and retires it.
void _kdispatch_withdraw_timer_for_item(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    kdispatch_timer_t timer = _kdispatch_dequeue_timer_for_item(self, item);

    if (timer) {
        _kdispatch_retire_timer(self, timer);
    }
}


static errno_t _kdispatch_arm_timer(kdispatch_t _Nonnull _Locked self, int flags, const nanotime_t* _Nonnull wtp, const nanotime_t* _Nonnull itp, kdispatch_item_t _Nonnull item)
{
    decl_try_err();
    kdispatch_timer_t timer;

    // Make sure that we got at least one worker
    if ((err = _kdispatch_ensure_worker_capacity(self, _KDISPATCH_EWC_TIMER)) != EOK) {
        return err;
    }


    if (self->timer_cache.first) {
        timer = (kdispatch_timer_t)self->timer_cache.first;
        _queue_remove_first(&self->timer_cache);
        self->timer_cache_count--;
    }
    else {
        err = kalloc(sizeof(struct kdispatch_timer), (void**)&timer);
        if (err != EOK) {
            return err;
        }
    }


    item->qe = QUEUE_NODE_INIT;
    item->state = KDISPATCH_STATE_SCHEDULED;
    item->flags &= ~_KDISPATCH_ITEM_FLAG_CANCELLED;

    timer->timer_qe = QUEUE_NODE_INIT;
    timer->item = item;
    timer->deadline = *wtp;
    timer->interval = *itp;

    if ((flags & KDISPATCH_SUBMIT_ABSTIME) == 0) {
        nanotime_t now;

        clock_gettime(g_mono_clock, &now);
        nanotime_add(&timer->deadline, &now, &timer->deadline);
    }


    _kdispatch_queue_timer(self, timer);


    // Notify all workers.
    // XXX improve this. Not ideal that we might cause a wakeup storm where we
    // XXX wake up all workers though only one is needed to execute the timer.
    _kdispatch_wakeup_all_workers(self);

    return EOK;
}

void _kdispatch_rearm_timer(kdispatch_t _Nonnull _Locked self, kdispatch_timer_t _Nonnull timer)
{
    nanotime_t now;

    // Repeating timer: rearm it with the next fire date that's in
    // the future (the next fire date we haven't already missed).
    clock_gettime(g_mono_clock, &now);
    do  {
        nanotime_add(&timer->deadline, &timer->deadline, &timer->interval);
    } while (nanotime_le(&timer->deadline, &now) && nanotime_gt(&timer->interval, &NANOTIME_ZERO));


    timer->timer_qe = QUEUE_NODE_INIT;
    timer->item->state = KDISPATCH_STATE_SCHEDULED;
    timer->item->flags &= ~_KDISPATCH_ITEM_FLAG_CANCELLED;


    _kdispatch_queue_timer(self, timer);

    // No need to wake up workers because this is getting called from a worker
    // and thus at least one worker is clearly alive.
}


////////////////////////////////////////////////////////////////////////////////
// MARK: API

// Returns true if 'itp' is a valid repeat interval
static bool _kdispatch_isvalid_interval(const nanotime_t* _Nullable itp)
{
    // A zero interval would make the timer fire continuously
    return (itp && nanotime_isvalid(itp) && nanotime_gt(itp, &NANOTIME_ZERO)) ? true : false;
}

errno_t kdispatch_item_after(kdispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    if (!nanotime_isvalid(wtp) || item->func == NULL) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->state >= _DISPATCHER_STATE_TERMINATING) {
        throw(ETERMINATED);
    }
    if (item->state == KDISPATCH_STATE_SCHEDULED || item->state == KDISPATCH_STATE_EXECUTING
        || (item->state == KDISPATCH_STATE_IDLE && item->type == _KDISPATCH_TYPE_USER_SIGNAL_ITEM)) {
        throw(EBUSY);
    }

    item->type = _KDISPATCH_TYPE_USER_TIMER;
    item->flags = 0;

    err = _kdispatch_arm_timer(self, flags, wtp, &NANOTIME_INF, item);

catch:
    mtx_unlock(&self->mutex);

    return err;
}

errno_t kdispatch_item_repeating(kdispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, const nanotime_t* _Nonnull itp, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    if (!nanotime_isvalid(wtp) || !_kdispatch_isvalid_interval(itp) || item->func == NULL) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->state >= _DISPATCHER_STATE_TERMINATING) {
        throw(ETERMINATED);
    }
    if (item->state == KDISPATCH_STATE_SCHEDULED || item->state == KDISPATCH_STATE_EXECUTING
        || (item->state == KDISPATCH_STATE_IDLE && item->type == _KDISPATCH_TYPE_USER_SIGNAL_ITEM)) {
        throw(EBUSY);
    }

    item->type = _KDISPATCH_TYPE_USER_TIMER;
    item->flags = _KDISPATCH_ITEM_FLAG_REPEATING;

    err = _kdispatch_arm_timer(self, flags, wtp, itp, item);

catch:
    mtx_unlock(&self->mutex);

    return err;
}

errno_t kdispatch_after(kdispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, kdispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    decl_try_err();

    if (!nanotime_isvalid(wtp) || func == NULL) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->state < _DISPATCHER_STATE_TERMINATING) {
        kdispatch_conv_item_t item = (kdispatch_conv_item_t)_kdispatch_acquire_cached_conv_item(self, _async_adapter_func);
    
        if (item) {
            item->super.type = _KDISPATCH_TYPE_CONV_TIMER;
            item->super.flags = _KDISPATCH_ITEM_FLAG_CACHEABLE;
            item->func = (int (*)(void*))func;
            item->arg = arg;

            err = _kdispatch_arm_timer(self, flags, wtp, &NANOTIME_INF, (kdispatch_item_t)item);
            if (err != EOK) {
                _kdispatch_cache_item(self, (kdispatch_item_t)item);
            }
        }
        else {
            err = ENOMEM;
        }
    }
    else {
        err = ETERMINATED;
    }
    mtx_unlock(&self->mutex);

    return err;
}

errno_t kdispatch_repeating(kdispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, const nanotime_t* _Nonnull itp, kdispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    decl_try_err();

    if (!nanotime_isvalid(wtp) || !_kdispatch_isvalid_interval(itp) || func == NULL) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->state < _DISPATCHER_STATE_TERMINATING) {
        kdispatch_conv_item_t item = (kdispatch_conv_item_t)_kdispatch_acquire_cached_conv_item(self, _async_adapter_func);

        if (item) {
            item->super.type = _KDISPATCH_TYPE_CONV_TIMER;
            item->super.flags = _KDISPATCH_ITEM_FLAG_CACHEABLE | _KDISPATCH_ITEM_FLAG_REPEATING;
            item->func = (int (*)(void*))func;
            item->arg = arg;

            err = _kdispatch_arm_timer(self, flags, wtp, itp, (kdispatch_item_t)item);
            if (err != EOK) {
                _kdispatch_cache_item(self, (kdispatch_item_t)item);
            }
        }
        else {
            err = ENOMEM;
        }
    }
    else {
        err = ETERMINATED;
    }
    mtx_unlock(&self->mutex);

    return err;
}
