//
//  dispatch_priv.h
//  libdispatch
//
//  Created by Dietmar Planitzer on 7/10/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _DISPATCH_PRIV_H
#define _DISPATCH_PRIV_H 1

#include <dispatch.h>
#include <assert.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/cnd.h>
#include <serena/signal.h>
#include <serena/sigset.h>
#include <serena/vcpu.h>

__CPP_BEGIN

// Permissible item state transitions:
// IDLE         -> SCHEDULED
// SCHEDULED    -> EXECUTING | CANCELLED
// EXECUTING    -> FINISHED | CANCELLED
// FINISHED     -> SCHEDULED
// CANCELLED    -> SCHEDULED
//
// The transition from SCHEDULED | EXECUTING to CANCELLED is done indirectly by
// first setting the _DISPATCH_ITEM_FLAG_CANCELLED flag on the item to indicate
// that the item should be cancelled. Since cancelling is a voluntary and
// cooperative task, the item (if it is already in EXECUTING state) has to
// recognize the cancel request and act on it before we can transition the item
// to CANCELLED state.

#define _DISPATCH_MAX_CONV_ITEM_CACHE_COUNT 8
#define _DISPATCH_MAX_TIMER_CACHE_COUNT     4


struct dispatch_conv_item {
    struct dispatch_item    super;
    int _Nonnull            (*func)(void*);
    void* _Nullable         arg;
    int                     result;
};
typedef struct dispatch_conv_item* dispatch_conv_item_t;


struct dispatch_timer {
    queue_node_t                timer_qe;
    dispatch_item_t _Nonnull    item;
    nanotime_t                  deadline;   // Time when the timer fires next
    nanotime_t                  interval;   // Time interval until next time the timer should fire (if repeating) 
};
typedef struct dispatch_timer* dispatch_timer_t;


struct dispatch_sigtrap {
    queue_t monitors;
    int     count;
};
typedef struct dispatch_sigtrap* dispatch_sigtrap_t;


// _dispatch_worker_create() adoption mode
#define _DISPATCH_ACQUIRE_VCPU      0
#define _DISPATCH_ADOPT_MAIN_VCPU   1


struct dispatch_worker {
    deque_node_t                worker_qe;

    queue_t                     work_queue;
    size_t                      work_count;

    dispatch_item_t _Nullable   current_item;   // currently executing item
    dispatch_timer_t _Nullable  current_timer;  // and timer

    vcpu_t _Nonnull             vcpu;
    vcpuid_t                    id;

    sigset_t                    hotsigs;

    dispatch_t _Nonnull         owner;

    int8_t                      adoption;  // _DISPATCH_XXX_VCPU; tells us whether the worker acquired or adopted its vcpu
    bool                        allow_relinquish;   // whether the worker is free to relinquish or not
    bool                        is_suspended;   // set to true by the worker when it has picked up on the dispatcher suspending state
};
typedef struct dispatch_worker* dispatch_worker_t;

extern dispatch_worker_t _Nullable _dispatch_worker_create(dispatch_t _Nonnull owner, int ownership);
extern void _dispatch_worker_destroy(dispatch_worker_t _Nullable self);

extern void _dispatch_worker_wakeup(dispatch_worker_t _Nonnull _Locked self);
extern void _dispatch_worker_submit(dispatch_worker_t _Nonnull _Locked self, dispatch_item_t _Nonnull item, bool doWakeup);
extern dispatch_item_t _Nullable _dispatch_worker_find_item(dispatch_worker_t _Nonnull self, dispatch_item_func_t _Nonnull func, void* _Nullable arg);
extern bool _dispatch_worker_withdraw_item(dispatch_worker_t _Nonnull self, dispatch_item_t _Nonnull item);
extern void _dispatch_worker_drain(dispatch_worker_t _Nonnull _Locked self);

extern void _dispatch_worker_run(dispatch_worker_t _Nonnull self);

extern vcpu_key_t __os_dispatch_key;
#define _dispatch_worker_current() \
(dispatch_worker_t)vcpu_specific(__os_dispatch_key)


// Internal item flags
#define _DISPATCH_ITEM_FLAG_AWAITABLE   DISPATCH_SUBMIT_AWAITABLE

// Item is cancelled and should enter cancelled state once execution has finished.
#define _DISPATCH_ITEM_FLAG_CANCELLED   0x20

// Item is owned by the dispatcher and should be moved back to the work item
// cache when done.
#define _DISPATCH_ITEM_FLAG_CACHEABLE   0x40

// The item is repeating (eg associated with a repeating timer) and should be
// auto-resubmitted if not cancelled. 
#define _DISPATCH_ITEM_FLAG_REPEATING   0x80


// Item type
#define _DISPATCH_TYPE_USER_ITEM        0x01    // user owned
#define _DISPATCH_TYPE_USER_SIGNAL_ITEM 0x02    // user owned
#define _DISPATCH_TYPE_USER_TIMER       0x03    // user owned
#define _DISPATCH_TYPE_CONV_ITEM        0x04    // cacheable, dispatcher owned
#define _DISPATCH_TYPE_CONV_TIMER       0x05    // cacheable, dispatcher owned


// Dispatcher state
#define _DISPATCHER_STATE_ACTIVE        0
#define _DISPATCHER_STATE_SUSPENDING    1
#define _DISPATCHER_STATE_SUSPENDED     2
#define _DISPATCHER_STATE_TERMINATING   3
#define _DISPATCHER_STATE_TERMINATED    4


// _dispatch_ensure_worker_capacity() call reason
#define _DISPATCH_EWC_WORK_ITEM     0
#define _DISPATCH_EWC_SIGNAL_ITEM   1
#define _DISPATCH_EWC_TIMER         2


// Signal used to indicate that a new work item has been added to the dispatcher.
// This signal is marked as allocated.
#define _SIG_DISPATCH   SIG_USER_MAX


struct dispatch {
    mtx_t                           mutex;
    cnd_t                           cond;
    dispatch_attr_t                 attr;
    vcpuid_t                        group_id;        // Constant over lifetime

    deque_t                         workers;        // Each worker has its own work item queue
    size_t                          worker_count;

    queue_t                         zombie_items;   // Items that are done and joinable

    queue_t                         item_cache;
    size_t                          item_cache_count;

    queue_t                         timers;         // The timer queue is shared by all workers
    queue_t                         timer_cache;
    size_t                          timer_cache_count;

    dispatch_sigtrap_t _Nullable    sigtraps;
    sigset_t                        alloced_sigs;

    volatile int                    state;
    int                             suspension_count;

    char                            name[DISPATCH_MAX_NAME_LENGTH + 1];
};

#define _dispatch_is_fixed_concurrency(__self) \
((__self)->attr.minConcurrency == (__self)->attr.maxConcurrency)

extern void _dispatch_retire_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item);
extern void _dispatch_zombify_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item);
extern void _dispatch_cache_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item);
extern dispatch_item_t _Nullable _dispatch_acquire_cached_conv_item(dispatch_t _Nonnull _Locked self, dispatch_item_func_t func);
extern void _dispatch_wakeup_all_workers(dispatch_t _Nonnull self);
extern int _dispatch_ensure_worker_capacity(dispatch_t _Nonnull self, int reason);
extern dispatch_item_t _Nullable _dispatch_steal_work_item(dispatch_t _Nonnull self);
extern bool _dispatch_isactive(dispatch_t _Nonnull _Locked self);


extern void _dispatch_rearm_timer(dispatch_t _Nonnull _Locked self, dispatch_timer_t _Nonnull timer);
extern dispatch_timer_t _Nullable _dispatch_find_timer(dispatch_t _Nonnull self, dispatch_item_func_t _Nonnull func, void* _Nullable arg);
extern void _dispatch_withdraw_timer_for_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item);
extern void _dispatch_drain_timers(dispatch_t _Nonnull _Locked self);
extern void _dispatch_retire_timer(dispatch_t _Nonnull _Locked self, dispatch_timer_t _Nonnull timer);

extern void _dispatch_withdraw_signal_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item);
extern void _dispatch_retire_signal_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item);
extern void _dispatch_submit_items_for_signal(dispatch_t _Nonnull _Locked self, int signo, dispatch_worker_t _Nonnull worker);
extern bool _dispatch_rearm_signal_item(dispatch_t _Nonnull _Locked self, dispatch_item_t _Nonnull item);
extern void _dispatch_drain_signal_items(dispatch_t _Nonnull _Locked self);
extern sigset_t _dispatch_armed_sigs(dispatch_t _Nonnull _Locked self);

_Noreturn extern void _dispatch_relinquish_worker(dispatch_t _Nonnull _Locked self, dispatch_worker_t _Nonnull worker);

extern void _async_adapter_func(dispatch_item_t _Nonnull item);
extern bool _dispatch_item_has_func(dispatch_item_t _Nonnull item, dispatch_item_func_t _Nonnull func, void* _Nullable arg);

__CPP_END

#endif /* _DISPATCH_PRIV_H */
