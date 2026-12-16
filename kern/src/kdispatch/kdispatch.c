//
//  kdispatch.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/10/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "kdispatch_priv.h"
#include <stdint.h>
#include <string.h>
#include <process/kerneld.h>


// Expects:
// - 'self' points to sizeof(struct kdispatch) 0 bytes
static errno_t _kdispatch_init(kdispatch_t _Nonnull self, const kdispatch_attr_t* _Nonnull attr)
{
    if (attr->maxConcurrency < 1 || attr->maxConcurrency > INT8_MAX || attr->minConcurrency > attr->maxConcurrency) {
        return EINVAL;
    }
    if (attr->qos < KDISPATCH_QOS_BACKGROUND || attr->qos > KDISPATCH_QOS_REALTIME) {
        return EINVAL;
    }
    if (attr->priority < KDISPATCH_PRI_LOWEST || attr->priority > KDISPATCH_PRI_HIGHEST) {
        return EINVAL;
    }


    mtx_init(&self->mutex);

    self->attr = *attr;
    self->group_id = new_vcpu_groupid();
    self->state = _DISPATCHER_STATE_ACTIVE;
    self->alloced_sigs = sig_bit(_SIG_DISPATCH);

    cnd_init(&self->cond);

    // The name is constant from here on. Set it before any worker exists
    if (attr->name && attr->name[0] != '\0') {
        strncpy(self->name, attr->name, KDISPATCH_MAX_NAME_LENGTH);
    }

    return EOK;
}

errno_t kdispatch_create(const kdispatch_attr_t* _Nonnull attr, kdispatch_t _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    kdispatch_t self = NULL;
    
    *pOutSelf = NULL;

    err = kalloc_cleared(sizeof(struct kdispatch), (void**)&self);
    if (err != EOK) {
        return err;
    }
    err = _kdispatch_init(self, attr);
    if (err != EOK) {
        kfree(self);
        return err;
    }


    // Hold the lock while we acquire workers because the workers that we've
    // already acquired may access the worker list while we add more workers
    mtx_lock(&self->mutex);
    for (size_t i = 0; i < attr->minConcurrency; i++) {
        err = _kdispatch_acquire_worker(self);
        if (err != EOK) {
            break;
        }
    }
    mtx_unlock(&self->mutex);

    if (err == EOK) {
        *pOutSelf = self;
        return EOK;
    }


    // Not all workers could be acquired. Terminate the workers that we did
    // acquire before we free the dispatcher
    kdispatch_terminate(self, KDISPATCH_TERMINATE_AWAIT_ALL);
    kdispatch_destroy(self);

    return err;
}

errno_t kdispatch_destroy(kdispatch_t _Nullable self)
{
    if (self) {
        if (self->state < _DISPATCHER_STATE_TERMINATED || !queue_empty(&self->zombie_items)) {
            return EBUSY;
        }


        queue_for_each(&self->timer_cache, queue_node_t, it,
            kfree(it);
        )
        self->timer_cache = QUEUE_INIT;


        queue_for_each(&self->item_cache, queue_node_t, it,
            kfree(it);
        )
        self->item_cache = QUEUE_INIT;


        if (self->sigtraps) {
            kfree(self->sigtraps);
            self->sigtraps = NULL;
        }

        self->workers = DEQUE_INIT;
        self->work_queue = QUEUE_INIT;
        self->zombie_items = QUEUE_INIT;
        self->timers = QUEUE_INIT;

        cnd_deinit(&self->cond);
        mtx_deinit(&self->mutex);

        kfree(self);
    }

    return EOK;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Workers

errno_t _kdispatch_acquire_worker(kdispatch_t _Nonnull _Locked self)
{
    decl_try_err();
    kdispatch_worker_t worker;
    
    err = _kdispatch_worker_create(self, &worker);
    if (err != EOK) {
        return err;
    }

    deque_add_last(&self->workers, &worker->worker_qe);
    self->worker_count++;

    return EOK;
}

_Noreturn void _kdispatch_relinquish_worker(kdispatch_t _Nonnull _Locked self, kdispatch_worker_t _Nonnull worker)
{
    deque_remove(&self->workers, &worker->worker_qe);
    self->worker_count--;
    vcpu_current()->dispatch_worker = NULL;

    _kdispatch_worker_destroy(worker);

    cnd_broadcast(&self->cond);
    mtx_unlock(&self->mutex);

    Process_RelinquishCurrentVirtualProcessor(gKernelProcess);
    /* NO RETURN */
}

void _kdispatch_wakeup_all_workers(kdispatch_t _Nonnull self)
{
    deque_for_each(&self->workers, struct kdispatch_worker, it,
        _kdispatch_worker_wakeup(it);
    )
}

errno_t _kdispatch_ensure_worker_capacity(kdispatch_t _Nonnull _Locked self, int reason)
{
    bool doCreate = false;

    if (self->worker_count < self->attr.minConcurrency || self->worker_count == 0) {
        // Timers and signal monitors need at least one worker too
        doCreate = true;
    }
    else if (reason == _KDISPATCH_EWC_WORK_ITEM && self->worker_count < self->attr.maxConcurrency) {
        doCreate = true;
    }


    if (doCreate) {
        const errno_t err = _kdispatch_acquire_worker(self);

        // Don't make the submit fail outright if we can't allocate a new worker
        // and this was just about adding one more.
        if (err != EOK && self->worker_count == 0) {
            return err;
        }
    }

    return EOK;
}

// Wakes up one worker that is waiting for work. Returns true if an idle worker
// was found and false otherwise.
static bool _kdispatch_wakeup_idle_worker(kdispatch_t _Nonnull _Locked self)
{
    deque_for_each(&self->workers, struct kdispatch_worker, it,
        if (it->is_idle) {
            // Clear the flag so that the next submit wakes up a different worker
            it->is_idle = false;
            _kdispatch_worker_wakeup(it);
            return true;
        }
    )

    return false;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Work Items

// Moves 'item' to scheduled state and adds it to the end of the shared work
// queue. Does not wake up any worker.
void _kdispatch_enqueue_item(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    item->qe = QUEUE_NODE_INIT;
    item->state = KDISPATCH_STATE_SCHEDULED;
    item->flags &= ~_KDISPATCH_ITEM_FLAG_CANCELLED;

    _queue_add_last(&self->work_queue, &item->qe);
}

// Removes 'item' from the work queue. Returns true if the item was found. The
// caller is responsible for retiring the item.
bool _kdispatch_withdraw_item(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    kdispatch_item_t pip = NULL;

    queue_for_each(&self->work_queue, struct kdispatch_item, it,
        if (it == item) {
            queue_remove(&self->work_queue, (pip) ? &pip->qe : NULL, &it->qe);
            return true;
        }

        pip = it;
    )

    return false;
}

// Retires all items that are still on the work queue in cancelled state
static void _kdispatch_drain_items(kdispatch_t _Nonnull _Locked self)
{
    while (!queue_empty(&self->work_queue)) {
        kdispatch_item_t cip = (kdispatch_item_t)queue_remove_first(&self->work_queue);

        // The item never ran: retire it in cancelled state
        cip->flags |= _KDISPATCH_ITEM_FLAG_CANCELLED;
        _kdispatch_retire_item(self, cip);
    }
}

static errno_t _kdispatch_submit(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    // Allow the submission of an Idle, Finished or Cancelled state item
    if (item->state == KDISPATCH_STATE_SCHEDULED || item->state == KDISPATCH_STATE_EXECUTING) {
        return EBUSY;
    }


    // Hand the item to an idle worker if there is one. Otherwise acquire one
    // more worker if we are allowed to. If not, then the item will be picked up
    // by the next worker that finishes its current item.
    if (!_kdispatch_wakeup_idle_worker(self)) {
        if ((err = _kdispatch_ensure_worker_capacity(self, _KDISPATCH_EWC_WORK_ITEM)) != EOK) {
            return err;
        }
    }

    _kdispatch_enqueue_item(self, item);

    return EOK;
}

void _kdispatch_retire_item(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    if ((item->flags & _KDISPATCH_ITEM_FLAG_CANCELLED) != 0) {
        item->state = KDISPATCH_STATE_CANCELLED;
    }
    else {
        item->state = KDISPATCH_STATE_FINISHED;
    }


    if ((item->flags & _KDISPATCH_ITEM_FLAG_AWAITABLE) != 0) {
        _kdispatch_zombify_item(self, item);
    }
    else if ((item->flags & _KDISPATCH_ITEM_FLAG_CACHEABLE) != 0) {
        _kdispatch_cache_item(self, item);
    }
    else if (item->retireFunc) {
        item->retireFunc(item);
    }
}

static errno_t _kdispatch_await(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    // A non-awaitable item is retired (and possibly freed) by the dispatcher
    // when it is done. It may never be accessed again after it has finished.
    if ((item->flags & _KDISPATCH_ITEM_FLAG_AWAITABLE) == 0) {
        return EINVAL;
    }

    while (item->state < KDISPATCH_STATE_FINISHED) {
        const errno_t err = cnd_wait(&self->cond, &self->mutex);
        
        if (err != EOK) {
            return err;
        }
    }


    bool foundIt = false;
    kdispatch_item_t pip = NULL;
    queue_for_each(&self->zombie_items, struct kdispatch_item, it,
        if (it == item) {
            foundIt = true;
            break;
        }
        pip = it;
    )


    if (foundIt) {
        if (pip) {
            queue_remove(&self->zombie_items, &pip->qe, &item->qe);
        }
        else {
            _queue_remove_first(&self->zombie_items);
        }
    }

    return EOK;
}

void _kdispatch_zombify_item(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    item->qe = QUEUE_NODE_INIT;
    _queue_add_last(&self->zombie_items, &item->qe);
    cnd_broadcast(&self->cond);
}

static kdispatch_item_t _Nullable _kdispatch_find_item(kdispatch_t _Nonnull self, kdispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    queue_for_each(&self->work_queue, struct kdispatch_item, it,
        if (_kdispatch_item_has_func(it, func, arg)) {
            return it;
        }
    )

    return NULL;
}

bool _kdispatch_item_has_func(kdispatch_item_t _Nonnull item, kdispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    bool hasFunc;
    bool hasArg;

    switch (item->type) {
        case _KDISPATCH_TYPE_CONV_ITEM:
        case _KDISPATCH_TYPE_CONV_TIMER:
            hasFunc = func == (kdispatch_item_func_t)((kdispatch_conv_item_t)item)->func;
            hasArg = (arg == KDISPATCH_IGNORE_ARG) || (((kdispatch_conv_item_t)item)->arg == arg);
            break;

        case _KDISPATCH_TYPE_USER_ITEM:
        case _KDISPATCH_TYPE_USER_SIGNAL_ITEM:
        case _KDISPATCH_TYPE_USER_TIMER:
            hasFunc = func == item->func;
            hasArg = true;
            break;

        default:
            hasFunc = false;
            hasArg = false;
            break;
    }

    return hasFunc && hasArg;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Item Cache

kdispatch_item_t _Nullable _kdispatch_acquire_cached_conv_item(kdispatch_t _Nonnull _Locked self, kdispatch_item_func_t func)
{
    kdispatch_item_t ip;

    if (self->item_cache.first) {
        ip = (kdispatch_item_t)self->item_cache.first;
        _queue_remove_first(&self->item_cache);
        self->item_cache_count--;
    }
    else {
        kalloc(sizeof(struct kdispatch_conv_item), (void**)&ip);
    }

    if (ip) {
        ip->qe = QUEUE_NODE_INIT;
        ip->func = func;
        ip->retireFunc = NULL;
        ip->type = 0;
        ip->subtype = 0;
        ip->flags = 0;
        ip->state = KDISPATCH_STATE_IDLE;
    }

    return ip;
}

void _kdispatch_cache_item(kdispatch_t _Nonnull _Locked self, kdispatch_item_t _Nonnull item)
{
    if (self->item_cache_count < _KDISPATCH_MAX_CONV_ITEM_CACHE_COUNT) {
        item->qe = QUEUE_NODE_INIT;
        _queue_add_first(&self->item_cache, &item->qe);
        self->item_cache_count++;
    }
    else {
        kfree(item);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: API

// Returns true if the caller is executing on a worker of the serial dispatcher
// 'self'. A synchronous submission would wait forever for itself in this case.
static bool _kdispatch_is_serial_self(kdispatch_t _Nonnull self)
{
    const kdispatch_worker_t wp = _kdispatch_worker_current();

    return (wp && wp->owner == self && self->attr.maxConcurrency == 1) ? true : false;
}

// Returns true if 'item' is scheduled, executing or waiting as an armed signal
// monitor. Such an item can not be submitted again.
static bool _kdispatch_item_isbusy(kdispatch_item_t _Nonnull item)
{
    return (item->state == KDISPATCH_STATE_SCHEDULED
            || item->state == KDISPATCH_STATE_EXECUTING
            || (item->state == KDISPATCH_STATE_IDLE && item->type == _KDISPATCH_TYPE_USER_SIGNAL_ITEM)) ? true : false;
}

errno_t kdispatch_item_async(kdispatch_t _Nonnull self, int flags, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    if (item->func == NULL) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->state >= _DISPATCHER_STATE_TERMINATING) {
        err = ETERMINATED;
    }
    else if (_kdispatch_item_isbusy(item)) {
        // Don't touch the type and flags of an item that is in flight
        err = EBUSY;
    }
    else {
        item->type = _KDISPATCH_TYPE_USER_ITEM;
        item->flags = (uint8_t)(flags & _KDISPATCH_ITEM_FLAG_AWAITABLE);
        err = _kdispatch_submit(self, item);
    }
    mtx_unlock(&self->mutex);
    return err;
}

errno_t kdispatch_item_sync(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    if (item->func == NULL) {
        return EINVAL;
    }
    if (_kdispatch_is_serial_self(self)) {
        return EDEADLK;
    }

    mtx_lock(&self->mutex);
    if (self->state >= _DISPATCHER_STATE_TERMINATING) {
        err = ETERMINATED;
    }
    else if (_kdispatch_item_isbusy(item)) {
        // Don't touch the type and flags of an item that is in flight
        err = EBUSY;
    }
    else {
        item->type = _KDISPATCH_TYPE_USER_ITEM;
        item->flags = _KDISPATCH_ITEM_FLAG_AWAITABLE;
        err = _kdispatch_submit(self, item);
        if (err == EOK) {
            err = _kdispatch_await(self, item);
        }
        if (err == EOK && item->state == KDISPATCH_STATE_CANCELLED) {
            err = ECANCELED;
        }
    }
    mtx_unlock(&self->mutex);

    return err;
}

errno_t kdispatch_item_await(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    decl_try_err();

    mtx_lock(&self->mutex);
    err = _kdispatch_await(self, item);
    mtx_unlock(&self->mutex);
    return err;
}


void _async_adapter_func(kdispatch_item_t _Nonnull item)
{
    kdispatch_conv_item_t ip = (kdispatch_conv_item_t)item;

    // 'func' was stored as a converted kdispatch_async_func_t. Convert it back
    // before calling it
    ((kdispatch_async_func_t)ip->func)(ip->arg);
}

errno_t kdispatch_async(kdispatch_t _Nonnull self, kdispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    decl_try_err();

    if (func == NULL) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    if (self->state < _DISPATCHER_STATE_TERMINATING) {
       kdispatch_conv_item_t item = (kdispatch_conv_item_t)_kdispatch_acquire_cached_conv_item(self, _async_adapter_func);
    
        if (item) {
            item->super.type = _KDISPATCH_TYPE_CONV_ITEM;
            item->super.flags = _KDISPATCH_ITEM_FLAG_CACHEABLE;
            item->func = (int (*)(void*))func;
            item->arg = arg;
            err = _kdispatch_submit(self, (kdispatch_item_t)item);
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


static void _sync_adapter_func(kdispatch_item_t _Nonnull item)
{
    kdispatch_conv_item_t ip = (kdispatch_conv_item_t)item;

    ip->result = ip->func(ip->arg);
}

errno_t kdispatch_sync(kdispatch_t _Nonnull self, kdispatch_sync_func_t _Nonnull func, void* _Nullable arg)
{
    decl_try_err();

    if (func == NULL) {
        return EINVAL;
    }
    if (_kdispatch_is_serial_self(self)) {
        return EDEADLK;
    }

    mtx_lock(&self->mutex);
    if (self->state < _DISPATCHER_STATE_TERMINATING) {
        kdispatch_conv_item_t item = (kdispatch_conv_item_t)_kdispatch_acquire_cached_conv_item(self, _sync_adapter_func);
    
        if (item) {
            item->super.type = _KDISPATCH_TYPE_CONV_ITEM;
            item->super.flags = _KDISPATCH_ITEM_FLAG_CACHEABLE | _KDISPATCH_ITEM_FLAG_AWAITABLE;
            item->func = (int (*)(void*))func;
            item->arg = arg;
            item->result = 0;
            err = _kdispatch_submit(self, (kdispatch_item_t)item);
            if (err == EOK) {
                err = _kdispatch_await(self, (kdispatch_item_t)item);
                if (err == EOK) {
                    err = (item->super.state == KDISPATCH_STATE_CANCELLED) ? ECANCELED : item->result;
                }
            }

            if (item->super.state == KDISPATCH_STATE_SCHEDULED || item->super.state == KDISPATCH_STATE_EXECUTING) {
                // The wait failed while the item is still in flight. Let the
                // worker move it back to the cache once it is done with it
                item->super.flags &= ~_KDISPATCH_ITEM_FLAG_AWAITABLE;
            }
            else {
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


static void _kdispatch_do_cancel_item(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    switch (item->state) {
        case KDISPATCH_STATE_IDLE:
            // A signal monitor waits in idle state for its signal
            if (item->type == _KDISPATCH_TYPE_USER_SIGNAL_ITEM) {
                item->flags |= _KDISPATCH_ITEM_FLAG_CANCELLED;
                _kdispatch_withdraw_signal_item(self, item);
            }
            break;

        case KDISPATCH_STATE_SCHEDULED:
            item->flags |= _KDISPATCH_ITEM_FLAG_CANCELLED;
            
            switch (item->type) {
                case _KDISPATCH_TYPE_USER_ITEM:
                case _KDISPATCH_TYPE_CONV_ITEM:
                    if (_kdispatch_withdraw_item(self, item)) {
                        _kdispatch_retire_item(self, item);
                    }
                    break;

                case _KDISPATCH_TYPE_USER_TIMER:
                case _KDISPATCH_TYPE_CONV_TIMER:
                    _kdispatch_withdraw_timer_for_item(self, item);
                    break;
                
                case _KDISPATCH_TYPE_USER_SIGNAL_ITEM:
                    _kdispatch_withdraw_signal_item(self, item);
                    break;

                default:
                    abort();
            }
            break;

        case KDISPATCH_STATE_EXECUTING:
            item->flags |= _KDISPATCH_ITEM_FLAG_CANCELLED;
            break;

        default:
            break;
    }
}

void kdispatch_cancel_item(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    mtx_lock(&self->mutex);
    _kdispatch_do_cancel_item(self, item);
    mtx_unlock(&self->mutex);
}

void kdispatch_cancel(kdispatch_t _Nonnull self, int flags, kdispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    mtx_lock(&self->mutex);
    kdispatch_worker_t wp = _kdispatch_worker_current();

    // Only look at the current item if the caller is a worker of 'self'
    if (wp && wp->owner == self && wp->current_item && _kdispatch_item_has_func(wp->current_item, func, arg)) {
        _kdispatch_do_cancel_item(self, wp->current_item);
    }
    else {
        kdispatch_timer_t timer = _kdispatch_find_timer(self, func, arg);
        kdispatch_item_t item = (timer) ? timer->item : _kdispatch_find_item(self, func, arg);

        if (item) {
            _kdispatch_do_cancel_item(self, item);
        }
    }
    mtx_unlock(&self->mutex);
}

bool kdispatch_current_item_cancelled(void)
{
    kdispatch_worker_t wp = _kdispatch_worker_current();

    // See dispatch_current_item() why this is safe
    if (wp && wp->current_item) {
        return (wp->current_item->state == KDISPATCH_STATE_CANCELLED || (wp->current_item->flags & _KDISPATCH_ITEM_FLAG_CANCELLED) != 0) ? true : false;
    }
    else {
        return false;
    }
}

bool kdispatch_item_cancelled(kdispatch_t _Nonnull self, kdispatch_item_t _Nonnull item)
{
    mtx_lock(&self->mutex);
    const bool r = (item->state == KDISPATCH_STATE_CANCELLED || (item->flags & _KDISPATCH_ITEM_FLAG_CANCELLED) != 0) ? true : false;
    mtx_unlock(&self->mutex);
    return r;
}


kdispatch_t _Nullable kdispatch_current_queue(void)
{
    kdispatch_worker_t wp = _kdispatch_worker_current();
    return (wp) ? wp->owner : NULL;
}

kdispatch_item_t _Nullable kdispatch_current_item(void)
{
    kdispatch_worker_t wp = _kdispatch_worker_current();
    // It is safe to access worker.current here without taking the dispatcher
    // lock because (a) the fact we got a worker pointer proofs that the caller
    // is executing in the context of this worker and (b) the only way for the
    // caller to execute in this context is that it is executing in the context
    // of an active item and (c) the worker.context field can not change (is
    // effectively constant) as long as this function here executes because by
    // executing this function we prevent the item context from going away before
    // we're done here.
    return (wp) ? wp->current_item : NULL;
}


static void _kdispatch_apply_policy(kdispatch_t _Nonnull _Locked self, int qos, int priority)
{
    vcpu_policy_t policy;

    policy.version = sizeof(vcpu_policy_t);
    policy.qos.grade = qos;
    policy.qos.priority = priority;
    
    self->attr.qos = qos;
    self->attr.priority = priority;

    deque_for_each(&self->workers, struct kdispatch_worker, it,
        vcpu_set_policy(it->vcpu, &policy);
    )
}

int kdispatch_priority(kdispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);
    const int r = self->attr.priority;
    mtx_unlock(&self->mutex);
    return r;
}

errno_t kdispatch_setpriority(kdispatch_t _Nonnull self, int priority)
{
    if (priority < KDISPATCH_PRI_LOWEST || priority > KDISPATCH_PRI_HIGHEST) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    _kdispatch_apply_policy(self, self->attr.qos, priority);
    mtx_unlock(&self->mutex);
    
    return EOK;
}

int kdispatch_qos(kdispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);
    const int r = self->attr.qos;
    mtx_unlock(&self->mutex);
    return r;
}

errno_t kdispatch_setqos(kdispatch_t _Nonnull self, int qos)
{
    if (qos < KDISPATCH_QOS_BACKGROUND || qos > KDISPATCH_QOS_REALTIME) {
        return EINVAL;
    }

    mtx_lock(&self->mutex);
    _kdispatch_apply_policy(self, qos, self->attr.priority);
    mtx_unlock(&self->mutex);
    
    return EOK;
}

void kdispatch_concurrency_info(kdispatch_t _Nonnull self, kdispatch_concurrency_info_t* _Nonnull info)
{
    mtx_lock(&self->mutex);
    info->minimum = self->attr.minConcurrency;
    info->maximum = self->attr.maxConcurrency;
    info->current = self->worker_count;
    mtx_unlock(&self->mutex);
}

errno_t kdispatch_name(kdispatch_t _Nonnull self, char* _Nonnull buf, size_t buflen)
{
    // The name is constant over the lifetime of the dispatcher. We don't take
    // the lock because this function is also called from the fatal exception
    // path, where the lock may be held by the vcpu that crashed.
    const size_t len = strlen(self->name);

    if (buflen == 0) {
        return EINVAL;
    }
    if (buflen < (len + 1)) {
        return ERANGE;
    }
    memcpy(buf, self->name, len + 1);

    return EOK;
}


errno_t kdispatch_suspend(kdispatch_t _Nonnull self)
{
    decl_try_err();
    const kdispatch_worker_t wp = _kdispatch_worker_current();

    // A worker of 'self' would wait forever for itself to suspend
    if (wp && wp->owner == self) {
        return EDEADLK;
    }


    mtx_lock(&self->mutex);

    if (self->state >= _DISPATCHER_STATE_TERMINATING) {
        mtx_unlock(&self->mutex);
        return ETERMINATED;
    }

    self->suspension_count++;
    if (self->state == _DISPATCHER_STATE_ACTIVE) {
        self->state = _DISPATCHER_STATE_SUSPENDING;

        // Wake up idle workers so that they notice the state change
        _kdispatch_wakeup_all_workers(self);
    }


    // Wait for all workers to have reached suspended state before we switch
    // the dispatcher to suspended state
    for (;;) {
        if (self->state >= _DISPATCHER_STATE_TERMINATING) {
            // The dispatcher has been terminated while we were waiting
            self->suspension_count--;
            err = ETERMINATED;
            break;
        }
        if (self->state == _DISPATCHER_STATE_SUSPENDED) {
            break;
        }


        bool hasStillActiveWorker = false;

        deque_for_each(&self->workers, struct kdispatch_worker, it,
            if (!it->is_suspended) {
                hasStillActiveWorker = true;
                break;
            }
        )

        if (!hasStillActiveWorker) {
            self->state = _DISPATCHER_STATE_SUSPENDED;
            // Wake up other kdispatch_suspend() callers that are waiting
            cnd_broadcast(&self->cond);
            break;
        }

        cnd_wait(&self->cond, &self->mutex);
    }

    mtx_unlock(&self->mutex);
    return err;
}

void kdispatch_resume(kdispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);

    if (self->state < _DISPATCHER_STATE_TERMINATING) {
        if (self->suspension_count > 0) {
            self->suspension_count--;
            if (self->suspension_count == 0) {
                self->state = _DISPATCHER_STATE_ACTIVE;
                _kdispatch_wakeup_all_workers(self);
            }
        }
    }

    mtx_unlock(&self->mutex);
}


void kdispatch_terminate(kdispatch_t _Nonnull self, int flags)
{
    bool isAwaitable = false;

    mtx_lock(&self->mutex);
    if (self->state < _DISPATCHER_STATE_TERMINATING) {
        self->state = _DISPATCHER_STATE_TERMINATING;
        isAwaitable = true;

        if ((flags & KDISPATCH_TERMINATE_CANCEL_ALL) == KDISPATCH_TERMINATE_CANCEL_ALL) {
            _kdispatch_drain_items(self);
        }
        // Timers and signal monitors are drained no matter what
        _kdispatch_drain_timers(self);
        _kdispatch_drain_signal_items(self);


        // Wake up all workers to inform them about the state change and
        // kdispatch_suspend() callers that may be waiting for the workers
        _kdispatch_wakeup_all_workers(self);
        cnd_broadcast(&self->cond);
    }
    mtx_unlock(&self->mutex);


    // kdispatch_await_termination() returns EDEADLK if we are called from a
    // worker of 'self'. Termination continues asynchronously in this case
    if (isAwaitable && (flags & KDISPATCH_TERMINATE_AWAIT_ALL) == KDISPATCH_TERMINATE_AWAIT_ALL) {
        (void)kdispatch_await_termination(self);
    }
}

errno_t kdispatch_await_termination(kdispatch_t _Nonnull self)
{
    decl_try_err();
    const kdispatch_worker_t wp = _kdispatch_worker_current();

    // A worker of 'self' would wait forever for itself to exit
    if (wp && wp->owner == self) {
        return EDEADLK;
    }

    mtx_lock(&self->mutex);
    switch (self->state) {
        case _DISPATCHER_STATE_ACTIVE:
        case _DISPATCHER_STATE_SUSPENDING:
        case _DISPATCHER_STATE_SUSPENDED:
            err = EINVAL;
            break;

        case _DISPATCHER_STATE_TERMINATING:
            while (self->worker_count > 0) {
                cnd_wait(&self->cond, &self->mutex);
            }
            self->state = _DISPATCHER_STATE_TERMINATED;
            break;

        case _DISPATCHER_STATE_TERMINATED:
            break;

        default:
            abort();
    }
    mtx_unlock(&self->mutex);
    
    return err;
}
