// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef EventSource_h
#define EventSource_h

#include <stdbool.h>
#include <ext/queue.h>
#include <kern/errno.h>
#include <kpi/evm.h>

struct EventMonitor;
struct EventRegistration;


// An event source is embedded in the object that generates events, e.g. a pipe. It
// maintains the list of registrations that want to know about a state change of
// this object. The list is protected by disabling preemption.
typedef struct EventSource {
    deque_t/*<EventRegistration>*/  observers;
} EventSource;


// The operations that an event monitor needs to find out about the state of the
// object that contains an event source.
typedef struct EventSourceMethods {

    // Makes sure that 'object' stays alive until release() is called. Invoked with
    // the monitor lock held. Must not take any other lock.
    void (* _Nonnull retain)(void* _Nonnull object);
    void (* _Nonnull release)(void* _Nonnull object);

    // Checks the current state of 'object'. Returns true if the object is ready and
    // stores the details in the 'events' and 'data' fields of 'evt'. Invoked
    // without holding any lock. May block for a short time.
    bool (* _Nonnull query)(void* _Nonnull object, struct EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt);
} EventSourceMethods;


// Registration states. Protected by disabling preemption
#define EVR_FLAG_ENABLED    0x01    /* The program wants to receive an event */
#define EVR_FLAG_READY      0x02    /* Is on the ready list of the monitor */
#define EVR_FLAG_CLAIMED    0x04    /* A waiter is checking the state of the source right now */
#define EVR_FLAG_PENDING    0x08    /* A post has arrived while the registration was claimed or disabled */
#define EVR_FLAG_REMOVED    0x10    /* Must not be delivered anymore */
#define EVR_FLAG_SIGNALED   0x20    /* See EventSource_Signal() */
#define EVR_FLAG_ONESHOT    0x40    /* Disabled when its event is delivered. Constant */
#define EVR_FLAG_DELIVERED  0x80    /* Is on the delivered list of the monitor. Goes back to the ready list */

// Connects an event source with an event monitor.
typedef struct EventRegistration {
    deque_node_t                        source_qe;  // EventSource.observers. Must be first. Protected by disabling preemption
    deque_node_t                        ready_qe;   // EventMonitor.ready or EventMonitor.delivered. Protected by disabling preemption
    struct EventRegistration* _Nullable next;       // Hash chain. Protected by the monitor lock

    struct EventMonitor* _Nonnull       monitor;    // Constant
    EventSource* _Nonnull               source;     // Constant
    const EventSourceMethods* _Nonnull  methods;    // Constant
    void* _Nonnull                      object;     // Constant. Weak reference

    int                                 type;       // Constant
    int                                 id;         // Constant
    unsigned int                        events;     // Constant
    size_t                              min_read;   // Constant
    size_t                              min_write;  // Constant
    void* _Nullable                     context;    // Constant

    int                                 use_count;  // Protected by disabling preemption
    unsigned int                        flags;      // Protected by disabling preemption
} EventRegistration;


extern void EventSource_Init(EventSource* _Nonnull self);

// All registrations must have been removed.
extern void EventSource_Deinit(EventSource* _Nonnull self);

// Returns true if nobody is observing this source.
#define EventSource_IsEmpty(__self) \
deque_empty(&(__self)->observers)

// Tells all monitors that are observing this source that the state of the source
// may have changed. 'pri_boost' is the priority boost for the vcpu that is woken up
// (see cnd_broadcast_with_boost()). May be called while holding any lock. However
// the lock that protects the state of the source must be held or the state must have
// been changed before the call. Never does an immediate context switch.
extern void EventSource_Post(EventSource* _Nonnull self, int pri_boost);

// Same as EventSource_Post() but only tells those that are waiting for FD_EVT_READABLE
// or FD_EVT_WRITABLE respectively and whose threshold has been reached. 'nbytes' is
// the number of bytes that are readable/writable now.
extern void EventSource_PostReadable(EventSource* _Nonnull self, size_t nbytes, int pri_boost);
extern void EventSource_PostWritable(EventSource* _Nonnull self, size_t nbytes, int pri_boost);


// For sources that report something that has happened instead of a state. Marks all
// registrations with the id 'id' as signaled and tells their monitors. A registration
// stays signaled until EventRegistration_TakeSignal() is called, even if it is disabled.
// Returns true if at least one such registration exists and false otherwise.
extern bool EventSource_Signal(EventSource* _Nonnull self, int id);

// Returns true if the registration is signaled and resets this state. Called from the
// query() method of a source.
extern bool EventRegistration_TakeSignal(EventRegistration* _Nonnull self);

#endif /* EventSource_h */
