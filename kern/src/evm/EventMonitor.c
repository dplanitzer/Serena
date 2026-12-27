// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "EventMonitor.h"
#include <assert.h>
#include <stddef.h>
#include <kern/kalloc.h>
#include <kern/sigset.h>
#include <sched/sched.h>
#include <sched/vcpu.h>


// The results of _take_ready()
enum {
    kTake_Nothing,      // The ready list is empty
    kTake_NotReady,     // Took a registration from the ready list but its source isn't ready
    kTake_Event         // Got an event
};

#define _hash_chain(__type, __id) \
((((unsigned int)(__id)) + (((unsigned int)(__type)) << 2)) & EVM_HASH_CHAIN_MASK)


errno_t EventMonitor_Create(size_t customCapacity, EventMonitorRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    EventMonitorRef self = NULL;

    if (customCapacity > EVM_POST_CAPACITY_MAX) {
        throw(EINVAL);
    }

    try(kalloc_cleared(sizeof(EventMonitor), (void**)&self));
    if (customCapacity > 0) {
        err = kalloc_cleared(customCapacity * sizeof(custom_event_t), (void**)&self->custom_queue);
        if (err != EOK) {
            kfree(self);
            self = NULL;
            throw(err);
        }
        self->custom_capacity = customCapacity;
    }

    mtx_init(&self->mtx);
    wq_init(&self->wq);

catch:
    *pOutSelf = self;
    return err;
}

void EventMonitor_Destroy(EventMonitorRef _Nullable self)
{
    if (self) {
        EventMonitor_Shutdown(self);

        assert(wq_deinit(&self->wq) == EOK);
        mtx_deinit(&self->mtx);
        kfree(self->custom_queue);
        kfree(self);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Registrations
////////////////////////////////////////////////////////////////////////////////

// Drops a use of 'reg' and frees it if this was the last one.
static void _release_registration(EventRegistration* _Nonnull reg)
{
    const int sps = preempt_disable();
    const int use_count = --reg->use_count;
    preempt_restore(sps);

    if (use_count == 0) {
        kfree(reg);
    }
}

// Returns the location of the pointer to the registration. The pointer is NULL if
// the registration doesn't exist.
static EventRegistration* _Nullable * _Nonnull _find_registration(EventMonitorRef _Nonnull _Locked self, int type, int id)
{
    EventRegistration** pp = &self->regs[_hash_chain(type, id)];

    while (*pp && ((*pp)->type != type || (*pp)->id != id)) {
        pp = &(*pp)->next;
    }
    return pp;
}

// Puts 'reg' on the ready list and wakes up a waiter. Does nothing if it is already
// on the list because a waiter was woken up for it when it was added. Does nothing
// either if it is on the delivered list. It is about to go back to the ready list and
// this wakes up a waiter too.
// @Entry Condition: preemption disabled
static void _make_ready_np(EventMonitorRef _Nonnull self, EventRegistration* _Nonnull reg, int pri_boost)
{
    if ((reg->flags & (EVR_FLAG_READY | EVR_FLAG_DELIVERED)) == 0) {
        reg->flags |= EVR_FLAG_READY;
        deque_add_last(&self->ready, &reg->ready_qe);

        // The caller may hold a lock that the waiter needs. So don't switch to it yet
        wq_wakeup_np(&self->wq, WAKEUP_ONE | WAKEUP_NO_IMMED_CSW, pri_boost);
    }
}

// Moves the registrations whose events were delivered back to the ready list. Their
// sources may still be ready. The next waiter finds out.
// @Entry Condition: preemption disabled
static void _requeue_delivered_np(EventMonitorRef _Nonnull self)
{
    deque_node_t* qe;

    while ((qe = deque_remove_first(&self->delivered)) != NULL) {
        EventRegistration* reg = deque_node_as(qe, ready_qe, EventRegistration);

        reg->flags &= ~EVR_FLAG_DELIVERED;
        reg->flags |= EVR_FLAG_READY;
        deque_add_last(&self->ready, &reg->ready_qe);
    }
}

// Removes the registration from its hash chain, its source and the ready list.
static void _unlink_registration(EventMonitorRef _Nonnull _Locked self, EventRegistration* _Nullable * _Nonnull pp)
{
    EventRegistration* reg = *pp;

    *pp = reg->next;
    reg->next = NULL;

    const int sps = preempt_disable();
    reg->flags |= EVR_FLAG_REMOVED;
    deque_remove(&reg->source->observers, &reg->source_qe);
    if ((reg->flags & EVR_FLAG_READY) != 0) {
        deque_remove(&self->ready, &reg->ready_qe);
        reg->flags &= ~EVR_FLAG_READY;
    }
    else if ((reg->flags & EVR_FLAG_DELIVERED) != 0) {
        deque_remove(&self->delivered, &reg->ready_qe);
        reg->flags &= ~EVR_FLAG_DELIVERED;
    }
    preempt_restore(sps);

    // A waiter may still be using the registration
    _release_registration(reg);
}

errno_t EventMonitor_AddRegistration(EventMonitorRef _Nonnull self, const evm_change_t* _Nonnull chg, EventSource* _Nonnull source, const EventSourceMethods* _Nonnull methods, void* _Nonnull object)
{
    decl_try_err();
    EventRegistration* reg = NULL;

    err = kalloc_cleared(sizeof(EventRegistration), (void**)&reg);
    if (err != EOK) {
        return err;
    }

    reg->monitor = self;
    reg->source = source;
    reg->methods = methods;
    reg->object = object;
    reg->type = chg->type;
    reg->id = chg->id;
    reg->events = chg->events;
    reg->min_read = chg->min_read;
    reg->min_write = chg->min_write;
    reg->context = chg->context;
    reg->use_count = 1;
    reg->flags = EVR_FLAG_ENABLED;
    if ((chg->flags & EVM_FLAG_ONESHOT) != 0) {
        reg->flags |= EVR_FLAG_ONESHOT;
    }


    mtx_lock(&self->mtx);
    EventRegistration** pp = _find_registration(self, chg->type, chg->id);

    if (self->is_closed) {
        err = EBADF;
    }
    else if (*pp) {
        err = EEXIST;
    }
    else {
        *pp = reg;

        // The source may already be ready. The next waiter finds out
        const int sps = preempt_disable();
        deque_add_last(&source->observers, &reg->source_qe);
        _make_ready_np(self, reg, 0);
        preempt_restore(sps);
    }
    mtx_unlock(&self->mtx);

    if (err != EOK) {
        kfree(reg);
    }

    return err;
}

errno_t EventMonitor_RemoveRegistration(EventMonitorRef _Nonnull self, int type, int id)
{
    decl_try_err();

    mtx_lock(&self->mtx);
    EventRegistration** pp = _find_registration(self, type, id);

    if (*pp) {
        _unlink_registration(self, pp);
    }
    else {
        err = ENOENT;
    }
    mtx_unlock(&self->mtx);

    return err;
}

errno_t EventMonitor_EnableRegistration(EventMonitorRef _Nonnull self, int type, int id)
{
    decl_try_err();

    mtx_lock(&self->mtx);
    EventRegistration* reg = *_find_registration(self, type, id);

    if (reg) {
        const int sps = preempt_disable();

        if ((reg->flags & EVR_FLAG_ENABLED) == 0) {
            reg->flags |= EVR_FLAG_ENABLED;

            // The next waiter checks the current state of the source
            _make_ready_np(self, reg, 0);
        }
        preempt_restore(sps);
    }
    else {
        err = ENOENT;
    }
    mtx_unlock(&self->mtx);

    return err;
}

void EventMonitor_PostRegistration_np(EventMonitorRef _Nonnull self, EventRegistration* _Nonnull reg, int pri_boost)
{
    if ((reg->flags & (EVR_FLAG_ENABLED | EVR_FLAG_CLAIMED)) == EVR_FLAG_ENABLED) {
        _make_ready_np(self, reg, pri_boost);
    }
    else {
        reg->flags |= EVR_FLAG_PENDING;
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Custom Events
////////////////////////////////////////////////////////////////////////////////

errno_t EventMonitor_PostCustomEvent(EventMonitorRef _Nonnull self, int id, intptr_t arg0, intptr_t arg1)
{
    decl_try_err();
    const int sps = preempt_disable();

    if (self->is_closed) {
        err = EBADF;
    }
    else if (self->custom_count == self->custom_capacity) {
        err = EAGAIN;
    }
    else {
        size_t idx = self->custom_first + self->custom_count;

        if (idx >= self->custom_capacity) {
            idx -= self->custom_capacity;
        }

        custom_event_t* evt = &self->custom_queue[idx];
        evt->id = id;
        evt->data[0] = arg0;
        evt->data[1] = arg1;

        self->custom_count++;
        if (self->custom_count == 1) {
            deque_add_last(&self->ready, &self->custom_qe);
        }
        wq_wakeup_np(&self->wq, WAKEUP_ONE, 0);
    }
    preempt_restore(sps);

    return err;
}

// Takes the oldest event from the queue. The queue goes to the end of the ready
// list if there are more events in it.
// @Entry Condition: preemption disabled
// @Entry Condition: the queue isn't empty and 'custom_qe' is not on the ready list
static void _take_custom_event_np(EventMonitorRef _Nonnull self, evm_event_t* _Nonnull evt)
{
    const custom_event_t* cp = &self->custom_queue[self->custom_first];

    evt->type = EVM_SRC_CUSTOM;
    evt->id = cp->id;
    evt->events = 0;
    evt->data[0] = cp->data[0];
    evt->data[1] = cp->data[1];
    evt->context = NULL;

    self->custom_first++;
    if (self->custom_first == self->custom_capacity) {
        self->custom_first = 0;
    }

    self->custom_count--;
    if (self->custom_count > 0) {
        deque_add_last(&self->ready, &self->custom_qe);
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Waiting
////////////////////////////////////////////////////////////////////////////////

// Checks the source of a registration that the caller has claimed. Returns true if
// 'evt' was filled in and should be delivered.
static bool _check_claimed_registration(EventMonitorRef _Nonnull self, EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    bool isReady = false;

    // The object can't go away as long as the registration exists. So we have to
    // get our reference to the object while the registration can't be removed
    mtx_lock(&self->mtx);
    const bool isRemoved = (reg->flags & EVR_FLAG_REMOVED) != 0;
    if (!isRemoved) {
        reg->methods->retain(reg->object);
    }
    mtx_unlock(&self->mtx);

    if (!isRemoved) {
        evt->type = reg->type;
        evt->id = reg->id;
        evt->events = 0;
        evt->data[0] = 0;
        evt->data[1] = 0;
        evt->context = reg->context;

        isReady = reg->methods->query(reg->object, reg, evt);
        reg->methods->release(reg->object);
    }


    const int sps = preempt_disable();
    reg->flags &= ~EVR_FLAG_CLAIMED;

    if ((reg->flags & EVR_FLAG_REMOVED) != 0) {
        isReady = false;
    }
    else if (isReady && (reg->flags & EVR_FLAG_ONESHOT) != 0) {
        // Stays quiet until the program enables it again
        reg->flags &= ~EVR_FLAG_ENABLED;
    }
    else if (isReady) {
        // The source may still be ready after the program has handled the event. It has
        // to be checked again. But not before the end of this EventMonitor_Wait() call
        // because it would return the same event more than once otherwise
        reg->flags &= ~EVR_FLAG_PENDING;
        reg->flags |= EVR_FLAG_DELIVERED;
        deque_add_last(&self->delivered, &reg->ready_qe);
    }
    else if ((reg->flags & EVR_FLAG_PENDING) != 0) {
        // The state may have changed after we've looked at it
        reg->flags &= ~EVR_FLAG_PENDING;
        _make_ready_np(self, reg, 0);
    }
    preempt_restore(sps);

    _release_registration(reg);

    return isReady;
}

// Takes the first entry from the ready list and checks whether it has an event.
static int _take_ready(EventMonitorRef _Nonnull self, evm_event_t* _Nonnull evt)
{
    EventRegistration* reg = NULL;
    const int sps = preempt_disable();
    deque_node_t* qe = deque_remove_first(&self->ready);

    if (qe == &self->custom_qe) {
        _take_custom_event_np(self, evt);
    }
    else if (qe) {
        reg = deque_node_as(qe, ready_qe, EventRegistration);
        reg->flags &= ~(EVR_FLAG_READY | EVR_FLAG_PENDING);
        reg->flags |= EVR_FLAG_CLAIMED;
        reg->use_count++;
    }
    preempt_restore(sps);


    if (qe == NULL) {
        return kTake_Nothing;
    }
    if (reg) {
        return (_check_claimed_registration(self, reg, evt)) ? kTake_Event : kTake_NotReady;
    }
    return kTake_Event;
}

errno_t EventMonitor_Wait(EventMonitorRef _Nonnull self, evm_event_t* _Nonnull events, size_t maxEvents, sigset_t sigs, ticks_t deadline, size_t* _Nonnull pOutCount, sigset_t* _Nonnull pOutSigs)
{
    decl_try_err();
    size_t count = 0;
    sigset_t rsigs = 0;
    bool isDone = false;

    while (!isDone) {
        // Collect events. The check of a source may block
        while (count < maxEvents) {
            evm_event_t evt;
            const int r = _take_ready(self, &evt);

            if (r == kTake_Nothing) {
                break;
            }
            if (r == kTake_Event) {
                events[count++] = evt;
            }
        }


        // There must be no gap between the last check and the wait
        const int sps = preempt_disable();
        vcpu_t vp = (vcpu_t)g_sched->running;

        if (vcpu_testabort_np() == EABORTED) {
            err = EABORTED;
            isDone = true;
        }
        else if (count > 0 || (vp->pending_sigs & sigs) != 0) {
            // Consume the signals last. A call that fails must not consume any
            rsigs = vp->pending_sigs & sigs;
            vp->pending_sigs &= ~rsigs;
            isDone = true;
        }
        else if (self->is_closed) {
            err = EBADF;
            isDone = true;
        }
        else if (deque_empty(&self->ready)) {
            vp->wait_sigs = sigs | SIGSET_ABORTS;
            err = wq_wait_np(&self->wq, deadline);
            vp->wait_sigs = 0;
            isDone = (err != EOK);
        }

        if (isDone) {
            _requeue_delivered_np(self);
        }
        if (isDone && !deque_empty(&self->ready)) {
            // We may have been woken up for an event that we don't take because of
            // e.g. an abort or a timeout. Pass the wakeup on. The source of an event
            // that we do take may still be ready too, unless it is one-shot
            wq_wakeup_np(&self->wq, WAKEUP_ONE | WAKEUP_NO_IMMED_CSW, 0);
        }
        preempt_restore(sps);
    }

    *pOutCount = count;
    *pOutSigs = rsigs;
    return err;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Shutdown
////////////////////////////////////////////////////////////////////////////////

void EventMonitor_Shutdown(EventMonitorRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    for (int i = 0; i < EVM_HASH_CHAIN_COUNT; i++) {
        while (self->regs[i]) {
            _unlink_registration(self, &self->regs[i]);
        }
    }

    const int sps = preempt_disable();
    self->is_closed = true;
    if (self->custom_count > 0) {
        deque_remove(&self->ready, &self->custom_qe);
        self->custom_count = 0;
    }
    wq_wakeup_np(&self->wq, WAKEUP_ALL, 0);
    preempt_restore(sps);
    mtx_unlock(&self->mtx);
}
