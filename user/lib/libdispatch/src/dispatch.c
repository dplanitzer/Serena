// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "dispatch_priv.h"
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <serena/fd.h>
#include <serena/signal.h>
#include <serena/spinlock.h>


static volatile dispatch_t _Nullable    g_main_dispatcher;
static struct dispatch      g_main_dispatcher_rec;
static volatile spinlock_t  g_main_lock;    // bss init corresponds to SPINLOCK_INIT


static int _dispatch_acquire_worker_with_ownership(dispatch_t _Nonnull _Locked self, int ownership);


// Expects:
// - 'self' points to sizeof(struct dispatch) 0 bytes
static bool _dispatch_init(dispatch_t _Nonnull self, const dispatch_attr_t* _Nonnull attr)
{
    if (attr->maxConcurrency < 1 || attr->maxConcurrency > INT8_MAX || attr->minConcurrency > attr->maxConcurrency) {
        errno = EINVAL;
        return false;
    }
    if (attr->qos < DISPATCH_QOS_BACKGROUND || attr->qos > DISPATCH_QOS_REALTIME) {
        errno = EINVAL;
        return false;
    }
    if (attr->priority < DISPATCH_PRI_LOWEST || attr->priority > DISPATCH_PRI_HIGHEST) {
        errno = EINVAL;
        return false;
    }


    int err = mtx_init(&self->mutex, mtx_plain);
    if (err != 0) {
        errno = err;
        return false;
    }

    self->attr = *attr;
    self->state = _DISPATCHER_STATE_ACTIVE;
    self->alloced_sigs = sig_bit(_SIG_DISPATCH);
    self->monitor = -1;

    err = cnd_init(&self->cond);
    if (err != 0) {
        mtx_destroy(&self->mutex);
        errno = err;
        return false;
    }

    if (attr->name && attr->name[0] != '\0') {
        strncpy(self->name, attr->name, DISPATCH_MAX_NAME_LENGTH);
    }

    return true;
}

dispatch_t _Nullable dispatch_create(const dispatch_attr_t* _Nonnull attr)
{
    dispatch_t self = calloc(1, sizeof(struct dispatch));
    
    if (self == NULL) {
        return NULL;
    }
    if (!_dispatch_init(self, attr)) {
        free(self);
        return NULL;
    }

    self->group_id = new_vcpu_groupid();


    // Hold the lock while we acquire workers because the workers that we've
    // already acquired may access the worker list while we add more workers
    mtx_lock(&self->mutex);
    for (size_t i = 0; i < attr->minConcurrency; i++) {
        if (_dispatch_acquire_worker_with_ownership(self, _DISPATCH_ACQUIRE_VCPU) != 0) {
            break;
        }
    }
    const bool hasAllWorkers = (self->worker_count == attr->minConcurrency);
    mtx_unlock(&self->mutex);

    if (hasAllWorkers) {
        return self;
    }


    // Not all workers could be acquired. Terminate the workers that we did
    // acquire before we free the dispatcher
    const int saved_errno = errno;
    dispatch_terminate(self, DISPATCH_TERMINATE_AWAIT_ALL);
    dispatch_destroy(self);
    errno = saved_errno;

    return NULL;
}

int dispatch_destroy(dispatch_t _Nullable self)
{
    if (self && self != g_main_dispatcher) {
        if (self->state < _DISPATCHER_STATE_TERMINATED || !queue_empty(&self->zombie_items)) {
            errno = EBUSY;
            return -1;
        }


        queue_for_each(&self->timer_cache, queue_node_t, it,
            free(it);
        )
        self->timer_cache = QUEUE_INIT;


        queue_for_each(&self->item_cache, queue_node_t, it,
            free(it);
        )
        self->item_cache = QUEUE_INIT;


        if (self->sigtraps) {
            free(self->sigtraps);
            self->sigtraps = NULL;
        }

        if (self->monitor != -1) {
            fd_close(self->monitor);
            self->monitor = -1;
        }

        self->workers = DEQUE_INIT;
        self->sources = DEQUE_INIT;
        self->work_queue = QUEUE_INIT;
        self->zombie_items = QUEUE_INIT;
        self->timers = QUEUE_INIT;

        cnd_destroy(&self->cond);
        mtx_destroy(&self->mutex);

        free(self);
    }

    return 0;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Workers

static int _dispatch_acquire_worker_with_ownership(dispatch_t _Nonnull _Locked self, int ownership)
{
    dispatch_worker_t worker = _dispatch_worker_create(self, ownership);

    if (worker) {
        deque_add_last(&self->workers, &worker->worker_qe);
        self->worker_count++;

        return 0;
    }

    return -1;
}

_Noreturn void _dispatch_relinquish_worker(dispatch_t _Nonnull _Locked self, dispatch_worker_t _Nonnull worker)
{
    const int adoption = worker->adoption;

    deque_remove(&self->workers, &worker->worker_qe);
    self->worker_count--;

    _dispatch_worker_destroy(worker);

    cnd_broadcast(&self->cond);
    mtx_unlock(&self->mutex);

    if (adoption == _DISPATCH_ACQUIRE_VCPU) {
        vcpu_relinquish_self();
    }
}

void _dispatch_wakeup_all_workers(dispatch_t _Nonnull self)
{
    deque_for_each(&self->workers, struct dispatch_worker, it,
        _dispatch_worker_wakeup(it);
    )
}

int _dispatch_ensure_worker_capacity(dispatch_t _Nonnull self, int reason)
{
    bool doCreate = false;

    if (self->worker_count < self->attr.minConcurrency || self->worker_count == 0) {
        // Timers, signal monitors and event sources need at least one worker too
        doCreate = true;
    }
    else if (reason == _DISPATCH_EWC_WORK_ITEM && self->worker_count < self->attr.maxConcurrency) {
        doCreate = true;
    }


    if (doCreate) {
        const int r = _dispatch_acquire_worker_with_ownership(self, _DISPATCH_ACQUIRE_VCPU);

        // Don't make the submit fail outright if we can't allocate a new worker
        // and this was just about adding one more.
        if (r != 0 && self->worker_count == 0) {
            return -1;
        }
    }

    return 0;
}

// Returns a worker that is waiting for work and NULL if there is none.
dispatch_worker_t _Nullable _dispatch_idle_worker(dispatch_t _Nonnull _Locked self)
{
    deque_for_each(&self->workers, struct dispatch_worker, it,
        if (it->is_idle) {
            return it;
        }
    )

    return NULL;
}

// Wakes up one worker that is waiting for work. Returns true if an idle worker
// was found and false otherwise.
static bool _dispatch_wakeup_idle_worker(dispatch_t _Nonnull _Locked self)
{
    dispatch_worker_t worker = _dispatch_idle_worker(self);

    if (worker) {
        // Clear the flag so that the next submit wakes up a different worker
        worker->is_idle = false;
        _dispatch_worker_wakeup(worker);
        return true;
    }

    return false;
}

// Returns true if at least one worker is waiting on the event monitor or will do so
// soon.
bool _dispatch_has_waiting_worker(dispatch_t _Nonnull _Locked self)
{
    deque_for_each(&self->workers, struct dispatch_worker, it,
        if (it->is_idle || it->is_starting) {
            return true;
        }
    )

    return false;
}

// Nobody notices that an event has arrived if all workers are busy. Adds one more
// worker in this case if we are allowed to. Must be called before a worker starts to
// execute an item.
void _dispatch_ensure_waiting_worker(dispatch_t _Nonnull _Locked self)
{
    if (self->armed_source_count > 0
        && self->state == _DISPATCHER_STATE_ACTIVE
        && self->worker_count < self->attr.maxConcurrency
        && !_dispatch_has_waiting_worker(self)) {
        // It's fine if this fails. The event is handled once a worker has finished
        (void)_dispatch_acquire_worker_with_ownership(self, _DISPATCH_ACQUIRE_VCPU);
    }
}

// Called by a worker that has added 'count' items to the work queue. The worker takes
// the first item on the queue itself. This function finds workers for the others.
void _dispatch_share_items(dispatch_t _Nonnull _Locked self, int count)
{
    const queue_node_t* np = self->work_queue.first;

    while (count-- > 0 && np && np->next) {
        if (!_dispatch_wakeup_idle_worker(self)) {
            (void)_dispatch_ensure_worker_capacity(self, _DISPATCH_EWC_WORK_ITEM);
        }
        np = np->next;
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Work Items

// Moves 'item' to scheduled state and adds it to the end of the shared work
// queue. Does not wake up any worker.
void _dispatch_enqueue_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    item->qe = QUEUE_NODE_INIT;
    item->state = DISPATCH_STATE_SCHEDULED;
    item->flags &= ~_DISPATCH_ITEM_FLAG_CANCELLED;

    _queue_add_last(&self->work_queue, &item->qe);
}

// Removes 'item' from the work queue. Returns true if the item was found. The
// caller is responsible for retiring the item.
bool _dispatch_withdraw_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    dispatch_item_t pip = NULL;

    queue_for_each(&self->work_queue, struct dispatch_item, it,
        if (it == item) {
            queue_remove(&self->work_queue, (pip) ? &pip->qe : NULL, &it->qe);
            return true;
        }

        pip = it;
    )

    return false;
}

// Retires all items that are still on the work queue in cancelled state
static void _dispatch_drain_items(dispatch_t _Nonnull _Locked self)
{
    while (!queue_empty(&self->work_queue)) {
        dispatch_item_t cip = (dispatch_item_t)queue_remove_first(&self->work_queue);

        // The item never ran: retire it in cancelled state
        cip->flags |= _DISPATCH_ITEM_FLAG_CANCELLED;
        if (_dispatch_is_source_item(cip)) {
            _dispatch_retire_source_item(self, cip);
        }
        else {
            _dispatch_retire_item(self, cip);
        }
    }
}

static int _dispatch_submit(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    // Allow the submission of an Idle, Finished or Cancelled state item
    if (item->state == DISPATCH_STATE_SCHEDULED || item->state == DISPATCH_STATE_EXECUTING) {
        errno = EBUSY;
        return -1;
    }


    // Hand the item to an idle worker if there is one. Otherwise acquire one
    // more worker if we are allowed to. If not, then the item will be picked up
    // by the next worker that finishes its current item.
    if (!_dispatch_wakeup_idle_worker(self)) {
        if (_dispatch_ensure_worker_capacity(self, _DISPATCH_EWC_WORK_ITEM) != 0) {
            return -1;
        }
    }

    _dispatch_enqueue_item(self, item);

    return 0;
}

void _dispatch_retire_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    if ((item->flags & _DISPATCH_ITEM_FLAG_CANCELLED) != 0) {
        item->state = DISPATCH_STATE_CANCELLED;
    }
    else {
        item->state = DISPATCH_STATE_FINISHED;
    }


    if ((item->flags & _DISPATCH_ITEM_FLAG_AWAITABLE) != 0) {
        _dispatch_zombify_item(self, item);
    }
    else if ((item->flags & _DISPATCH_ITEM_FLAG_CACHEABLE) != 0) {
        _dispatch_cache_item(self, item);
    }
    else if (item->retireFunc) {
        item->retireFunc(item);
    }
}

static int _dispatch_await(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    // A non-awaitable item is retired (and possibly freed) by the dispatcher
    // when it is done. It may never be accessed again after it has finished.
    if ((item->flags & _DISPATCH_ITEM_FLAG_AWAITABLE) == 0) {
        errno = EINVAL;
        return -1;
    }

    while (item->state < DISPATCH_STATE_FINISHED) {
        const int err = cnd_wait(&self->cond, &self->mutex);
        
        if (err != 0) {
            errno = err;
            return -1;
        }
    }


    bool foundIt = false;
    dispatch_item_t pip = NULL;
    queue_for_each(&self->zombie_items, struct dispatch_item, it,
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

    return 0;
}

void _dispatch_zombify_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    item->qe = QUEUE_NODE_INIT;
    _queue_add_last(&self->zombie_items, &item->qe);
    cnd_broadcast(&self->cond);
}

static dispatch_item_t _Nullable _dispatch_find_item(dispatch_t _Nonnull self, dispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    queue_for_each(&self->work_queue, struct dispatch_item, it,
        if (_dispatch_item_has_func(it, func, arg)) {
            return it;
        }
    )

    return NULL;
}

// Looks at the items that are executing on any of the workers
static dispatch_item_t _Nullable _dispatch_find_executing_item(dispatch_t _Nonnull _Locked self, dispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    deque_for_each(&self->workers, struct dispatch_worker, it,
        if (it->current_item && _dispatch_item_has_func(it->current_item, func, arg)) {
            return it->current_item;
        }
    )

    return NULL;
}

bool _dispatch_item_has_func(dispatch_item_t _Nonnull item, dispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    bool hasFunc;
    bool hasArg;

    switch (item->type) {
        case _DISPATCH_TYPE_CONV_ITEM:
        case _DISPATCH_TYPE_CONV_TIMER:
        case _DISPATCH_TYPE_CONV_SIGNAL_ITEM:
        case _DISPATCH_TYPE_CONV_SOURCE_ITEM:
            hasFunc = func == (dispatch_item_func_t)((dispatch_conv_item_t)item)->func;
            hasArg = (arg == DISPATCH_IGNORE_ARG) || (((dispatch_conv_item_t)item)->arg == arg);
            break;

        case _DISPATCH_TYPE_USER_ITEM:
        case _DISPATCH_TYPE_USER_SIGNAL_ITEM:
        case _DISPATCH_TYPE_USER_TIMER:
        case _DISPATCH_TYPE_USER_SOURCE_ITEM:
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

dispatch_item_t _Nullable _dispatch_acquire_cached_conv_item(dispatch_t _Nonnull _Locked self, dispatch_item_func_t func)
{
    dispatch_item_t ip;

    if (self->item_cache.first) {
        ip = (dispatch_item_t)self->item_cache.first;
        _queue_remove_first(&self->item_cache);
        self->item_cache_count--;
    }
    else {
        ip = malloc(sizeof(struct dispatch_conv_item));
    }

    if (ip) {
        ip->qe = QUEUE_NODE_INIT;
        ip->func = func;
        ip->retireFunc = NULL;
        ip->type = 0;
        ip->subtype = 0;
        ip->flags = 0;
        ip->state = DISPATCH_STATE_IDLE;
    }

    return ip;
}

// Returns an item that calls 'func' with 'arg'. The caller has to set the type and flags.
dispatch_item_t _Nullable _dispatch_acquire_async_item(dispatch_t _Nonnull _Locked self, dispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    dispatch_conv_item_t item = (dispatch_conv_item_t)_dispatch_acquire_cached_conv_item(self, _async_adapter_func);

    if (item) {
        item->func = (int (*)(void*))func;
        item->arg = arg;
    }

    return (dispatch_item_t)item;
}

void _dispatch_cache_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    if (self->item_cache_count < _DISPATCH_MAX_CONV_ITEM_CACHE_COUNT) {
        item->qe = QUEUE_NODE_INIT;
        _queue_add_first(&self->item_cache, &item->qe);
        self->item_cache_count++;
    }
    else {
        free(item);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: API

bool _dispatch_isactive(dispatch_t _Nonnull _Locked self)
{
    if (self->state < _DISPATCHER_STATE_TERMINATING) {
        return true;
    }

    errno = ETERMINATED;
    return false;
}

// Returns true if 'item' is scheduled, executing or waiting for a signal or an event.
// Such an item can not be submitted again.
bool _dispatch_item_isbusy(dispatch_item_t _Nonnull item)
{
    return (item->state == DISPATCH_STATE_SCHEDULED
            || item->state == DISPATCH_STATE_EXECUTING
            || (item->state == DISPATCH_STATE_IDLE
                && (_dispatch_is_signal_item(item) || _dispatch_is_source_item(item)))) ? true : false;
}

int dispatch_item_async(dispatch_t _Nonnull self, int flags, dispatch_item_t _Nonnull item)
{
    int r = -1;

    if (item->func == NULL) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    if (_dispatch_item_isbusy(item)) {
        // Don't touch the type and flags of an item that is in flight
        errno = EBUSY;
    }
    else if (_dispatch_isactive(self)) {
        item->type = _DISPATCH_TYPE_USER_ITEM;
        item->flags = (uint8_t)(flags & _DISPATCH_ITEM_FLAG_AWAITABLE);
        r = _dispatch_submit(self, item);
    }
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_item_sync(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item)
{
    int r = -1;

    if (item->func == NULL) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    if (_dispatch_item_isbusy(item)) {
        // Don't touch the type and flags of an item that is in flight
        errno = EBUSY;
    }
    else if (_dispatch_isactive(self)) {
        item->type = _DISPATCH_TYPE_USER_ITEM;
        item->flags = _DISPATCH_ITEM_FLAG_AWAITABLE;
        r = _dispatch_submit(self, item);
        if (r == 0) {
            r = _dispatch_await(self, item);
        }
    }
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_item_await(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item)
{
    mtx_lock(&self->mutex);
    const int r = _dispatch_await(self, item);
    mtx_unlock(&self->mutex);
    return r;
}


void _async_adapter_func(dispatch_item_t _Nonnull item)
{
    dispatch_conv_item_t ip = (dispatch_conv_item_t)item;

    // 'func' was stored as a converted dispatch_async_func_t. Convert it back
    // before calling it
    ((dispatch_async_func_t)ip->func)(ip->arg);
}

int dispatch_async(dispatch_t _Nonnull self, dispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    int r = -1;

    mtx_lock(&self->mutex);
    if (_dispatch_isactive(self)) {
       dispatch_conv_item_t item = (dispatch_conv_item_t)_dispatch_acquire_cached_conv_item(self, _async_adapter_func);
    
        if (item) {
            item->super.type = _DISPATCH_TYPE_CONV_ITEM;
            item->super.flags = _DISPATCH_ITEM_FLAG_CACHEABLE;
            item->func = (int (*)(void*))func;
            item->arg = arg;
            r = _dispatch_submit(self, (dispatch_item_t)item);
            if (r != 0) {
                _dispatch_cache_item(self, (dispatch_item_t)item);
            }
        }
    }
    mtx_unlock(&self->mutex);

    return r;
}


static void _sync_adapter_func(dispatch_item_t _Nonnull item)
{
    dispatch_conv_item_t ip = (dispatch_conv_item_t)item;

    ip->result = ip->func(ip->arg);
}

int dispatch_sync(dispatch_t _Nonnull self, dispatch_sync_func_t _Nonnull func, void* _Nullable arg)
{
    int r = -1;

    mtx_lock(&self->mutex);
    if (_dispatch_isactive(self)) {
        dispatch_conv_item_t item = (dispatch_conv_item_t)_dispatch_acquire_cached_conv_item(self, _sync_adapter_func);
    
        if (item) {
            item->super.type = _DISPATCH_TYPE_CONV_ITEM;
            item->super.flags = _DISPATCH_ITEM_FLAG_CACHEABLE | _DISPATCH_ITEM_FLAG_AWAITABLE;
            item->func = (int (*)(void*))func;
            item->arg = arg;
            item->result = 0;
            r = _dispatch_submit(self, (dispatch_item_t)item);
            if (r == 0) {
                r = _dispatch_await(self, (dispatch_item_t)item);
                if (r == 0) {
                    r = item->result;
                }
            }
            _dispatch_cache_item(self, (dispatch_item_t)item);
        }
    }
    mtx_unlock(&self->mutex);

    return r;
}


static void _dispatch_do_cancel_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item)
{
    switch (item->state) {
        case DISPATCH_STATE_IDLE:
            // A signal monitor waits in idle state for its signal
            if (_dispatch_is_signal_item(item)) {
                item->flags |= _DISPATCH_ITEM_FLAG_CANCELLED;
                _dispatch_withdraw_signal_item(self, item);
            }
            // Same for an item that waits for an event
            else if (_dispatch_is_source_item(item)) {
                item->flags |= _DISPATCH_ITEM_FLAG_CANCELLED;
                _dispatch_withdraw_source_item(self, item);
            }
            break;

        case DISPATCH_STATE_SCHEDULED:
            item->flags |= _DISPATCH_ITEM_FLAG_CANCELLED;
            
            switch (item->type) {
                case _DISPATCH_TYPE_USER_ITEM:
                case _DISPATCH_TYPE_CONV_ITEM:
                    if (_dispatch_withdraw_item(self, item)) {
                        _dispatch_retire_item(self, item);
                    }
                    break;

                case _DISPATCH_TYPE_USER_TIMER:
                case _DISPATCH_TYPE_CONV_TIMER:
                    _dispatch_withdraw_timer_for_item(self, item);
                    break;
                
                case _DISPATCH_TYPE_USER_SIGNAL_ITEM:
                case _DISPATCH_TYPE_CONV_SIGNAL_ITEM:
                    _dispatch_withdraw_signal_item(self, item);
                    break;

                case _DISPATCH_TYPE_USER_SOURCE_ITEM:
                case _DISPATCH_TYPE_CONV_SOURCE_ITEM:
                    _dispatch_withdraw_source_item(self, item);
                    break;

                default:
                    abort();
            }
            break;

        case DISPATCH_STATE_EXECUTING:
            item->flags |= _DISPATCH_ITEM_FLAG_CANCELLED;
            break;

        default:
            break;
    }
}

void dispatch_cancel_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item)
{
    mtx_lock(&self->mutex);
    _dispatch_do_cancel_item(self, item);
    mtx_unlock(&self->mutex);
}

void dispatch_cancel(dispatch_t _Nonnull self, int flags, dispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    mtx_lock(&self->mutex);
    dispatch_worker_t wp = _dispatch_worker_current();

    // Only look at the current item if the caller is a worker of 'self'
    if (wp && wp->owner == self && wp->current_item && _dispatch_item_has_func(wp->current_item, func, arg)) {
        _dispatch_do_cancel_item(self, wp->current_item);
    }
    else {
        dispatch_timer_t timer = _dispatch_find_timer(self, func, arg);
        dispatch_item_t item = (timer) ? timer->item : _dispatch_find_item(self, func, arg);

        if (item == NULL) {
            item = _dispatch_find_signal_item(self, func, arg);
        }
        if (item == NULL) {
            item = _dispatch_find_source_item(self, func, arg);
        }
        if (item == NULL) {
            // A repeating item would survive if it happens to execute on another worker
            // right now
            item = _dispatch_find_executing_item(self, func, arg);
        }
        if (item) {
            _dispatch_do_cancel_item(self, item);
        }
    }
    mtx_unlock(&self->mutex);
}

bool dispatch_current_item_cancelled(void)
{
    dispatch_worker_t wp = _dispatch_worker_current();

    // See dispatch_current_item() why this is safe
    if (wp && wp->current_item) {
        return (wp->current_item->state == DISPATCH_STATE_CANCELLED || (wp->current_item->flags & _DISPATCH_ITEM_FLAG_CANCELLED) != 0) ? true : false;
    }
    else {
        return false;
    }
}

bool dispatch_item_cancelled(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item)
{
    mtx_lock(&self->mutex);
    const bool r = (item->state == DISPATCH_STATE_CANCELLED || (item->flags & _DISPATCH_ITEM_FLAG_CANCELLED) != 0) ? true : false;
    mtx_unlock(&self->mutex);
    return r;
}


dispatch_t _Nullable dispatch_current_queue(void)
{
    dispatch_worker_t wp = _dispatch_worker_current();
    return (wp) ? wp->owner : NULL;
}

dispatch_item_t _Nullable dispatch_current_item(void)
{
    dispatch_worker_t wp = _dispatch_worker_current();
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


static void _dispatch_apply_policy(dispatch_t _Nonnull _Locked self, int qos, int priority)
{
    self->attr.qos = qos;
    self->attr.priority = priority;

    deque_for_each(&self->workers, struct dispatch_worker, it,
        vcpu_setqos(it->vcpu, qos, priority);
    )
}

int dispatch_priority(dispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);
    const int r = self->attr.priority;
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_setpriority(dispatch_t _Nonnull self, int priority)
{
    if (priority < DISPATCH_PRI_LOWEST || priority > DISPATCH_PRI_HIGHEST) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    _dispatch_apply_policy(self, self->attr.qos, priority);
    mtx_unlock(&self->mutex);
    
    return 0;
}

int dispatch_qos(dispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);
    const int r = self->attr.qos;
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_setqos(dispatch_t _Nonnull self, int qos)
{
    if (qos < DISPATCH_QOS_BACKGROUND || qos > DISPATCH_QOS_REALTIME) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    _dispatch_apply_policy(self, qos, self->attr.priority);
    mtx_unlock(&self->mutex);
    
    return 0;
}

void dispatch_concurrency_info(dispatch_t _Nonnull self, dispatch_concurrency_info_t* _Nonnull info)
{
    mtx_lock(&self->mutex);
    info->minimum = self->attr.minConcurrency;
    info->maximum = self->attr.maxConcurrency;
    info->current = self->worker_count;
    mtx_unlock(&self->mutex);
}

int dispatch_name(dispatch_t _Nonnull self, char* _Nonnull buf, size_t buflen)
{
    int r = 0;

    mtx_lock(&self->mutex);
    const size_t len = strlen(self->name);

    if (buflen == 0) {
        errno = EINVAL;
        r = -1;
        goto out;
    }
    if (buflen < (len + 1)) {
        errno = ERANGE;
        r = -1;
        goto out;
    }
    memcpy(buf, self->name, len + 1);

out:
    mtx_unlock(&self->mutex);
    return r;
}


dispatch_t _Nonnull dispatch_main_queue(void)
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    dispatch_t p = NULL;

    // spinlock: it's fine because there's virtually no contention on this lock
    //           once the main dispatcher has been allocated. There shouldn't be
    //           any contention on the lock while we're allocating the dispatcher
    //           because nobody besides the main vcpu should be in here at that
    //           time.
    // _DISPATCH_ADOPT_MAIN_VCPU: theoretically this may be called from some
    //           secondary vcpu before the main vcpu gets a chance to set things
    //           up.
    spin_lock(&g_main_lock);
    if (g_main_dispatcher == NULL) {
        memset(&g_main_dispatcher_rec, 0, sizeof(struct dispatch));
        if (!_dispatch_init(&g_main_dispatcher_rec, &attr)) {
            abort();
        }

        g_main_dispatcher_rec.group_id = vcpu_groupid(vcpu_main());
        if (_dispatch_acquire_worker_with_ownership(&g_main_dispatcher_rec, _DISPATCH_ADOPT_MAIN_VCPU) != 0) {
            abort();
        }

        g_main_dispatcher = &g_main_dispatcher_rec;
    }

    p = g_main_dispatcher;
    spin_unlock(&g_main_lock);

    return p;
}

_Noreturn void dispatch_run_main_queue(void)
{
    if (vcpu_self() != vcpu_main()) {
        abort();
    }

    _dispatch_worker_run((dispatch_worker_t)dispatch_main_queue()->workers.first);

    // Not reached: the main dispatcher can not be terminated
    abort();
}


int dispatch_suspend(dispatch_t _Nonnull self)
{
    const dispatch_worker_t wp = _dispatch_worker_current();
    int r = 0;

    // A worker of 'self' would wait forever for itself to suspend
    if (wp && wp->owner == self) {
        errno = EDEADLK;
        return -1;
    }


    mtx_lock(&self->mutex);

    if (!_dispatch_isactive(self)) {
        mtx_unlock(&self->mutex);
        return -1;
    }

    self->suspension_count++;
    if (self->state == _DISPATCHER_STATE_ACTIVE) {
        self->state = _DISPATCHER_STATE_SUSPENDING;

        // Wake up idle workers so that they notice the state change
        _dispatch_wakeup_all_workers(self);
    }


    // Wait for all workers to have reached suspended state before we switch
    // the dispatcher to suspended state
    for (;;) {
        if (self->state >= _DISPATCHER_STATE_TERMINATING) {
            // The dispatcher has been terminated while we were waiting
            self->suspension_count--;
            errno = ETERMINATED;
            r = -1;
            break;
        }
        if (self->state == _DISPATCHER_STATE_SUSPENDED) {
            break;
        }


        bool hasStillActiveWorker = false;

        deque_for_each(&self->workers, struct dispatch_worker, it,
            if (!it->is_suspended) {
                hasStillActiveWorker = true;
                break;
            }
        )

        if (!hasStillActiveWorker) {
            self->state = _DISPATCHER_STATE_SUSPENDED;
            // Wake up other dispatch_suspend() callers that are waiting
            cnd_broadcast(&self->cond);
            break;
        }

        cnd_wait(&self->cond, &self->mutex);
    }

    mtx_unlock(&self->mutex);
    return r;
}

void dispatch_resume(dispatch_t _Nonnull self)
{
    mtx_lock(&self->mutex);

    if (_dispatch_isactive(self)) {
        if (self->suspension_count > 0) {
            self->suspension_count--;
            if (self->suspension_count == 0) {
                self->state = _DISPATCHER_STATE_ACTIVE;
                _dispatch_wakeup_all_workers(self);
            }
        }
    }

    mtx_unlock(&self->mutex);
}


void dispatch_terminate(dispatch_t _Nonnull self, int flags)
{
    bool isAwaitable = false;

    mtx_lock(&self->mutex);
    if (self != g_main_dispatcher && self->state < _DISPATCHER_STATE_TERMINATING) {
        self->state = _DISPATCHER_STATE_TERMINATING;
        isAwaitable = true;

        if ((flags & DISPATCH_TERMINATE_CANCEL_ALL) == DISPATCH_TERMINATE_CANCEL_ALL) {
            _dispatch_drain_items(self);
        }
        // Timers, signal monitors and event sources are drained no matter what
        _dispatch_drain_timers(self);
        _dispatch_drain_signal_items(self);
        _dispatch_drain_source_items(self);


        // Wake up all workers to inform them about the state change
        _dispatch_wakeup_all_workers(self);
    }
    mtx_unlock(&self->mutex);


    if (isAwaitable && (flags & DISPATCH_TERMINATE_AWAIT_ALL) == DISPATCH_TERMINATE_AWAIT_ALL) {
        dispatch_await_termination(self);
    }
}

int dispatch_await_termination(dispatch_t _Nonnull self)
{
    const dispatch_worker_t wp = _dispatch_worker_current();
    int r;

    // A worker of 'self' would wait forever for itself to exit
    if (wp && wp->owner == self) {
        errno = EDEADLK;
        return -1;
    }

    mtx_lock(&self->mutex);
    switch (self->state) {
        case _DISPATCHER_STATE_ACTIVE:
        case _DISPATCHER_STATE_SUSPENDING:
        case _DISPATCHER_STATE_SUSPENDED:
            errno = EINVAL;
            r = -1;
            break;

        case _DISPATCHER_STATE_TERMINATING:
            while (self->worker_count > 0) {
                cnd_wait(&self->cond, &self->mutex);
            }
            self->state = _DISPATCHER_STATE_TERMINATED;
            r = 0;
            break;

        case _DISPATCHER_STATE_TERMINATED:
            r = 0;
            break;

        default:
            abort();
    }
    mtx_unlock(&self->mutex);
    return r;
}
