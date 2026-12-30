// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "dispatch_priv.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <serena/fd.h>


static int _cntl_monitor(dispatch_t _Nonnull _Locked self, int op, dispatch_source_t _Nonnull source, unsigned int events)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = op;
    chg.type = source->type;
    chg.id = source->id;
    chg.flags = (op == EVM_OP_ADD && source->is_oneshot) ? EVM_FLAG_ONESHOT : 0;
    chg.events = events;
    chg.context = (void*)source->serial;

    return (evm_cntl(self->monitor, &chg, 1) == 1) ? 0 : -1;
}

static dispatch_source_t _Nullable _find_source_for_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    deque_for_each(&self->sources, struct dispatch_source, it,
        if (it->item == item) {
            return it;
        }
    )

    return NULL;
}

// Finds the item no matter whether it is waiting for an event, scheduled or executing
dispatch_item_t _Nullable _dispatch_find_source_item(dispatch_t _Nonnull _Locked self, dispatch_item_func_t _Nonnull func, void* _Nullable arg)
{
    deque_for_each(&self->sources, struct dispatch_source, it,
        if (_dispatch_item_has_func(it->item, func, arg)) {
            return it->item;
        }
    )

    return NULL;
}

// Removes the source from the dispatcher and the event monitor and frees it.
static void _destroy_source(dispatch_t _Nonnull _Locked self, dispatch_source_t _Nonnull source)
{
    if (source->is_registered) {
        // Fails if the descriptor was closed or the child was reaped. This is fine
        (void)_cntl_monitor(self, EVM_OP_REMOVE, source, 0);
    }

    deque_remove(&self->sources, &source->source_qe);
    free(source);
}

// Creates the event monitor if it doesn't exist yet.
static int _ensure_monitor(dispatch_t _Nonnull _Locked self)
{
    if (self->monitor == -1) {
        self->monitor = evm_create(0);
        if (self->monitor == -1) {
            return -1;
        }

        // Idle workers have to switch from sig_wait() to evm_wait()
        _dispatch_wakeup_all_workers(self);
    }

    return 0;
}

static int _dispatch_item_on_source(dispatch_t _Nonnull _Locked self, int type, int id, unsigned int events, int itemType, int itemFlags, dispatch_item_t _Nonnull item)
{
    // Ensure that there's at least one worker alive
    if (_dispatch_ensure_worker_capacity(self, _DISPATCH_EWC_SOURCE_ITEM) != 0) {
        return -1;
    }
    if (_ensure_monitor(self) != 0) {
        return -1;
    }


    dispatch_source_t source = calloc(1, sizeof(struct dispatch_source));
    if (source == NULL) {
        return -1;
    }
    source->item = item;
    source->type = type;
    source->id = id;
    source->serial = ++self->next_source_serial;

    // The only worker of a serial dispatcher doesn't wait for events while it executes an
    // item or while there is something on the work queue. So a source can stay enabled all
    // the time. This saves a system call per event. In a concurrent dispatcher, another
    // worker would receive the same event again while the item is still executing.
    // A child is always one-shot because we find out that it was reaped when we try to
    // enable it again.
    source->is_oneshot = (self->attr.maxConcurrency > 1 || type == EVM_SRC_CHILD);

    if (_cntl_monitor(self, EVM_OP_ADD, source, events) != 0) {
        const int saved_errno = errno;

        free(source);
        errno = saved_errno;
        return -1;
    }


    // The monitor accepts a source only once. If we already have a source with the
    // same type and id, then its descriptor was closed or its child was reaped and
    // the id was reused. The registration in the monitor belongs to the new source
    deque_for_each(&self->sources, struct dispatch_source, it,
        if (it->type == type && it->id == id) {
            it->is_registered = false;
        }
    )
    source->is_registered = true;
    deque_add_last(&self->sources, &source->source_qe);

    item->qe = QUEUE_NODE_INIT;
    item->type = itemType;
    item->subtype = (uint8_t)type;
    item->flags = _DISPATCH_ITEM_FLAG_REPEATING | itemFlags;
    item->state = DISPATCH_STATE_IDLE;
    self->armed_source_count++;

    // The caller may be the only worker and it may be busy for a while
    _dispatch_ensure_waiting_worker(self);

    return 0;
}

// Moves the item that is waiting for the event 'evt' to the work queue. Returns the
// number of items that were added to the work queue. This is 0 if the item was
// cancelled after the caller has received the event.
int _dispatch_submit_item_for_event(dispatch_t _Nonnull _Locked self, const evm_event_t* _Nonnull evt)
{
    // The serial number tells us whether the event belongs to an old registration.
    // It isn't enough to look at the id because it may have been reused
    deque_for_each(&self->sources, struct dispatch_source, it,
        if ((void*)it->serial == evt->context) {
            if (it->item->state != DISPATCH_STATE_IDLE) {
                return 0;
            }

            self->armed_source_count--;
            _dispatch_enqueue_item(self, it->item);
            return 1;
        }
    )

    return 0;
}

// Gets the item ready for the next event after it has finished. Enables its source again
// if it is one-shot. Returns false if this isn't possible because the source is gone or
// the dispatcher is terminating.
bool _dispatch_rearm_source_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    if (self->state >= _DISPATCHER_STATE_TERMINATING) {
        return false;
    }

    dispatch_source_t source = _find_source_for_item(self, item);
    if (source == NULL || !source->is_registered) {
        return false;
    }
    if (source->is_oneshot && _cntl_monitor(self, EVM_OP_ENABLE, source, 0) != 0) {
        return false;
    }

    item->state = DISPATCH_STATE_IDLE;
    item->qe = QUEUE_NODE_INIT;
    self->armed_source_count++;
    return true;
}

// Retires an item that isn't on the work queue (anymore) together with its source.
void _dispatch_retire_source_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    // The source is already gone if the dispatcher is terminating
    dispatch_source_t source = _find_source_for_item(self, item);

    if (item->state == DISPATCH_STATE_IDLE) {
        self->armed_source_count--;
    }
    if (source) {
        _destroy_source(self, source);
    }

    _dispatch_retire_item(self, item);
}

// Retires an item that is waiting for an event (idle state) or that is on the work
// queue (scheduled state).
void _dispatch_withdraw_source_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item)
{
    const bool hasIt = (item->state == DISPATCH_STATE_IDLE) ? _find_source_for_item(self, item) != NULL : _dispatch_withdraw_item(self, item);

    if (hasIt) {
        _dispatch_retire_source_item(self, item);
    }
}

// Removes all sources. Retires the items that are waiting for an event in cancelled
// state. Items that are scheduled or executing are retired once they have finished.
void _dispatch_drain_source_items(dispatch_t _Nonnull _Locked self)
{
    while (!deque_empty(&self->sources)) {
        dispatch_source_t source = (dispatch_source_t)self->sources.first;
        dispatch_item_t item = source->item;

        if (item->state == DISPATCH_STATE_IDLE) {
            item->flags |= _DISPATCH_ITEM_FLAG_CANCELLED;
            _dispatch_retire_source_item(self, item);
        }
        else {
            _destroy_source(self, source);
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: API

static int _dispatch_monitor_source(dispatch_t _Nonnull self, int type, int id, unsigned int events, dispatch_item_t _Nonnull item)
{
    int r = -1;

    if (item->func == NULL) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    if (_dispatch_item_isbusy(item)) {
        errno = EBUSY;
    }
    else if (_dispatch_isactive(self)) {
        r = _dispatch_item_on_source(self, type, id, events, _DISPATCH_TYPE_USER_SOURCE_ITEM, 0, item);
    }
    mtx_unlock(&self->mutex);
    return r;
}

static int _dispatch_monitor_source_func(dispatch_t _Nonnull self, int type, int id, unsigned int events, dispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    int r = -1;

    if (func == NULL) {
        errno = EINVAL;
        return -1;
    }

    mtx_lock(&self->mutex);
    if (_dispatch_isactive(self)) {
        dispatch_item_t item = _dispatch_acquire_async_item(self, func, arg);

        if (item) {
            r = _dispatch_item_on_source(self, type, id, events, _DISPATCH_TYPE_CONV_SOURCE_ITEM, _DISPATCH_ITEM_FLAG_CACHEABLE, item);
            if (r != 0) {
                const int saved_errno = errno;

                _dispatch_cache_item(self, item);
                errno = saved_errno;
            }
        }
    }
    mtx_unlock(&self->mutex);
    return r;
}

int dispatch_item_on_fd(dispatch_t _Nonnull self, int fd, unsigned int events, dispatch_item_t _Nonnull item)
{
    return _dispatch_monitor_source(self, EVM_SRC_FD, fd, events, item);
}

int dispatch_item_on_proc_event(dispatch_t _Nonnull self, int event, dispatch_item_t _Nonnull item)
{
    return _dispatch_monitor_source(self, EVM_SRC_PROC, event, 0, item);
}

int dispatch_item_on_child(dispatch_t _Nonnull self, pid_t pid, dispatch_item_t _Nonnull item)
{
    return _dispatch_monitor_source(self, EVM_SRC_CHILD, pid, 0, item);
}

int dispatch_on_fd(dispatch_t _Nonnull self, int fd, unsigned int events, dispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    return _dispatch_monitor_source_func(self, EVM_SRC_FD, fd, events, func, arg);
}

int dispatch_on_proc(dispatch_t _Nonnull self, int event, dispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    return _dispatch_monitor_source_func(self, EVM_SRC_PROC, event, 0, func, arg);
}

int dispatch_on_child(dispatch_t _Nonnull self, pid_t pid, dispatch_async_func_t _Nonnull func, void* _Nullable arg)
{
    return _dispatch_monitor_source_func(self, EVM_SRC_CHILD, pid, 0, func, arg);
}
