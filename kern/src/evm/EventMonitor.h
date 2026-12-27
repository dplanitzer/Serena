// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef EventMonitor_h
#define EventMonitor_h

#include <evm/EventSource.h>
#include <hal/clock.h>
#include <kpi/signal.h>
#include <sched/mtx.h>
#include <sched/waitqueue.h>


#define EVM_HASH_CHAIN_COUNT    16
#define EVM_HASH_CHAIN_MASK     (EVM_HASH_CHAIN_COUNT - 1)


typedef struct custom_event {
    int         id;
    intptr_t    data[2];
} custom_event_t;


// An event monitor collects events from any number of sources and hands them out to
// the vcpus that are waiting for them. See kern/docs/EventModel.md.
//
// Locking:
// - the monitor lock 'mtx' protects the table of registrations. Nobody takes any
//   other lock while holding it, except for the lock of the heap. EventSource
//   observer lists are only changed while holding it (and with preemption disabled).
// - everything that is needed to post an event and to wait for one is protected by
//   disabling preemption. Thus posting is possible while holding any lock.
typedef struct EventMonitor {
    deque_node_t                        table_qe;       // HandlerTable.monitors. Must be first. Protected by the handler table lock

    mtx_t                               mtx;
    EventRegistration* _Nullable        regs[EVM_HASH_CHAIN_COUNT];     // (type, id) -> registration

    // Protected by disabling preemption
    struct waitqueue                    wq;             // All vcpus that are blocked in EventMonitor_Wait()
    deque_t                             ready;          // Registrations that should be checked and 'custom_qe'. In round-robin order
    deque_t                             delivered;      // Registrations without EVR_FLAG_ONESHOT whose event is about to be returned by EventMonitor_Wait()
    deque_node_t                        custom_qe;      // Is on the ready list if the custom event queue isn't empty
    custom_event_t* _Nullable           custom_queue;   // Ring buffer
    size_t                              custom_capacity;
    size_t                              custom_count;
    size_t                              custom_first;   // Index of the oldest event
    bool                                is_closed;
} EventMonitor;
typedef struct EventMonitor* EventMonitorRef;


// Creates a monitor that is able to queue up to 'customCapacity' custom events.
extern errno_t EventMonitor_Create(size_t customCapacity, EventMonitorRef _Nullable * _Nonnull pOutSelf);

// Shuts the monitor down and frees it. Nobody may be waiting on it anymore.
extern void EventMonitor_Destroy(EventMonitorRef _Nullable self);

// Removes all registrations, discards all custom events and wakes up all waiters.
// They, and all future waiters, return with EBADF.
extern void EventMonitor_Shutdown(EventMonitorRef _Nonnull self);


// Registers the source that 'chg' describes and enables it. The current state of
// the source is checked by the next waiter. 'object' is the object that contains
// 'source'. The monitor holds no reference to it. The caller has to guarantee that
// the registration is removed before 'object' is freed.
// Returns EEXIST if the source is already registered.
extern errno_t EventMonitor_AddRegistration(EventMonitorRef _Nonnull self, const evm_change_t* _Nonnull chg, EventSource* _Nonnull source, const EventSourceMethods* _Nonnull methods, void* _Nonnull object);

// Removes the registration of a source. Returns ENOENT if it isn't registered.
extern errno_t EventMonitor_RemoveRegistration(EventMonitorRef _Nonnull self, int type, int id);

// Enables a one-shot source again. Does nothing if the source is already enabled. This
// is always the case if it isn't one-shot. Returns ENOENT if it isn't registered.
extern errno_t EventMonitor_EnableRegistration(EventMonitorRef _Nonnull self, int type, int id);

// Called when the state of the source to which 'reg' belongs may have changed.
// 'pri_boost' is the priority boost for the vcpu that is woken up.
// @Entry Condition: preemption disabled
extern void EventMonitor_PostRegistration_np(EventMonitorRef _Nonnull self, EventRegistration* _Nonnull reg, int pri_boost);


// Queues a custom event. Returns EAGAIN if the queue is full.
extern errno_t EventMonitor_PostCustomEvent(EventMonitorRef _Nonnull self, int id, intptr_t arg0, intptr_t arg1);


// Waits until at least one event or one of the signals in 'sigs' is available.
// Returns up to 'maxEvents' events and all pending signals in 'sigs'. Signals are
// only consumed if the call is successful. 'maxEvents' must be > 0 and 'sigs' must
// not contain sticky signals. 'events' may be in user space.
// Returns ETIMEDOUT if 'deadline' was reached, EABORTED if the vcpu was aborted and
// EBADF if the monitor was shut down.
extern errno_t EventMonitor_Wait(EventMonitorRef _Nonnull self, evm_event_t* _Nonnull events, size_t maxEvents, sigset_t sigs, ticks_t deadline, size_t* _Nonnull pOutCount, sigset_t* _Nonnull pOutSigs);

#endif /* EventMonitor_h */
