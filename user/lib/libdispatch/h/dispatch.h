// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _DISPATCH_H
#define _DISPATCH_H 1

#include <_cmndef.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdnoreturn.h>
#include <ext/queue.h>
#include <ext/nanotime.h>
#include <kpi/fd.h>
#include <kpi/proc_event.h>
#include <kpi/types.h>
#include <kpi/vcpu.h>

__CPP_BEGIN

struct dispatch;
struct dispatch_item;
typedef struct dispatch_item* dispatch_item_t;
typedef struct dispatch* dispatch_t;

// A dispatcher or dispatch queue manages a FIFO queue of work items and
// dispatches those items to a set of virtual processors for execution. A
// serial dispatcher is a dispatcher that operates a single virtual processor
// while a concurrent dispatcher operates at least two virtual processors (and
// potentially many more than two).
//
// A dispatcher may have a fixed number of virtual processors associated with it
// or it may be configured such that it has the freedom to automatically
// relinquish and acquire virtual processors as needed.
//
// There are fundamentally two different ways to dispatch work to a dispatcher.
//
// Work may be dispatched asynchronously. This means that you create a work item
// and that you submit it to the dispatcher without indicating that the item
// should be awaitable. Submitting the item to the dispatcher transfers ownership
// of the item to the dispatcher. The dispatcher executes the item and then
// retires it by calling the retire function of the item once the item is done
// doing its work. There is no way to get back a result from a non-awaitable
// item. This is how you create and dispatch an asynchronous item:
//
// dispatch_item_t my_item = create_my_item(...);
//
// dispatch_item_async(my_dispatcher, 0, my_item);
//
// Work may be dispatched synchronously. This means that you create a work item
// mark it as awaitable, submit it, await it and then you retire it to free up
// all resources used by the item.
//
// Dispatching an item synchronously enables you to receive the result of the
// computation that the work item did. However you are fully responsible for
// managing the work item life time. The item will not be automatically retired
// by the dispatcher after the item is done. You have to do that yourself after
// you've awaited the item and retrieved its result.
//
// This is how you create and dispatch a synchronous item:
//
// dispatch_item_t my_item = create_my_item(...)
//
// dispatch_item_sync(my_dispatcher, my_item);
//
// Creating an item and dispatching it asynchronously and awaitable is an
// alternative way of doing this. Doing things this way gives you more
// flexibility:
//
// dispatch_item_t my_item = create_my_item(...);
//
// dispatch_item_async(my_dispatcher, DISPATCH_SUBMIT_AWAITABLE, my_item);
// ...
// dispatch_item_await(my_dispatcher, my_item);
// const int result = my_item->result;
// free_my_item(my_item);
//
// The nature of a work item
//
// A work item represents an invocation and as such observes value semantics.
// The function that is used to execute an item is a reference type - but the
// item itself is a value type. Thus a work item can not be submitted more than
// once and be associated with more than one dispatcher at the same time.


// The function responsible for implementing the work of an item.
typedef void (*dispatch_item_func_t)(dispatch_item_t _Nonnull item);

// A function which knows how to retire an item that has finished processing or
// was cancelled. Providing this function is optional. The dispatcher will do
// nothing special when retiring an item if the retire function is NULL. Eg it
// won't deallocate the item.
typedef void (*dispatch_retire_func_t)(dispatch_item_t _Nonnull item);


// Marks an item as awaitable. This means that the item will produce a result
// and that you want to wait for the item to finish its run. You wait for an
// item to finish its execution by calling dispatch_item_await() on it. The call
// will block until the item has finished processing. It is then safe to
// access the item to retrieve its result. Note that a timer-based item is
// never awaitable.
#define DISPATCH_SUBMIT_AWAITABLE   1

// Specifies that the deadline of a timer-based work item is an absolute time
// value instead of a duration relative to the current time.
#define DISPATCH_SUBMIT_ABSTIME     TIMER_ABSTIME


// The state of an item. Items start out in idle state and transition to pending
// state when they are submitted to a dispatcher. An item transitions to execute
// state when a worker has dequeued it from the work queue. An item finally
// reaches done state after it has finished processing. An item reached the
// cancelled state after it has finished processing and the dispatcher has been
// terminated by calling dispatch_terminate(true).
#define DISPATCH_STATE_IDLE         0
#define DISPATCH_STATE_SCHEDULED    1
#define DISPATCH_STATE_EXECUTING    2
#define DISPATCH_STATE_FINISHED     3
#define DISPATCH_STATE_CANCELLED    4


// The base type of a dispatch item. Embed this structure in your item
// specialization (must be the first field in your structure). You are expected
// to set up the 'func' and 'retireFunc' fields. All other fields will be
// initialized properly by dispatch_item_xxx().
//
// Note that a particular item instance can be queued at most once with a
// dispatcher. It is fine to re-submit it once it has completed execution but it
// can not be in pending or executing state more than once at the same time.
// Also note that an item may not be submitted to multiple dispatchers at the
// same time. The reasons are:
// serial queue: submitting the same item multiple times makes no sense since it
//               can only execute once at a time. Just execute it and then re-
//               submit.
// concurrent queue: items have state and having two or more vcpus execute the
//                   same item at the same time would make the state inconsistent.
struct dispatch_item {
    queue_node_t                        qe;
    dispatch_item_func_t _Nonnull       func;
    dispatch_retire_func_t _Nullable    retireFunc;
    uint8_t                             type;
    uint8_t                             subtype;
    uint8_t                             flags;
    volatile int8_t                     state;
};


// A convenience macro to initialize a dispatch item before it is submitted to
// a dispatcher.
#define DISPATCH_ITEM_INIT(__func, __retireFunc) \
(struct dispatch_item){NULL, (dispatch_item_func_t)(__func), (dispatch_retire_func_t)(__retireFunc), 0, 0, 0, 0}


// Quality of Service level. From highest to lowest.
// DISPATCH_QOS_REALTIME: kernel will minimize the scheduling latency. Realtime is always scheduled before anything else
// DISPATCH_QOS_BACKGROUND: no guarantee with regards to schedule latency.
#define DISPATCH_QOS_REALTIME       VCPU_QOS_REALTIME
#define DISPATCH_QOS_URGENT         VCPU_QOS_URGENT
#define DISPATCH_QOS_INTERACTIVE    VCPU_QOS_INTERACTIVE
#define DISPATCH_QOS_UTILITY        VCPU_QOS_UTILITY
#define DISPATCH_QOS_BACKGROUND     VCPU_QOS_BACKGROUND


// Priorities per QoS level
#define DISPATCH_PRI_HIGHEST    VCPU_PRI_HIGHEST
#define DISPATCH_PRI_NORMAL     VCPU_PRI_NORMAL
#define DISPATCH_PRI_LOWEST     VCPU_PRI_LOWEST


// Information about the current state of concurrency.
typedef struct dispatch_concurrency_info {
    size_t  minimum;    // Minimum required number of workers
    size_t  maximum;    // Maximum allowed number of workers
    size_t  current;    // Number of workers currently assigned to the dispatcher
} dispatch_concurrency_info_t;


#define DISPATCH_MAX_NAME_LENGTH    15

typedef struct dispatch_attr {
    int         version;            // Version 0
    size_t      minConcurrency;
    size_t      maxConcurrency;
    int         qos;
    int         priority;
    const char* _Nullable   name;   // Length limited to DISPATCH_MAX_NAME_LENGTH
    size_t      stackSize;          // Size of the user stack of a worker in bytes. 0 means default size. Does not apply to the main dispatcher
} dispatch_attr_t;


// Initializes a dispatch attribute object to set up a serial queue with
// interactive priority.
#define DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE       (dispatch_attr_t){0, 1, 1, DISPATCH_QOS_INTERACTIVE, DISPATCH_PRI_NORMAL, NULL, 0}

// Initializes a dispatch attribute object to set up a concurrent queue with
// exactly '__n' virtual processors and utility priority. This dispatcher does
// not relinquish unused vcpus. It maintains a fixed set of them.
#define DISPATCH_ATTR_INIT_FIXED_CONCURRENT_UTILITY(__n)  (dispatch_attr_t){0, __n, __n, DISPATCH_QOS_UTILITY, DISPATCH_PRI_NORMAL, NULL, 0}

// Initializes a dispatch attribute object to set up a concurrent queue with
// exactly '__n' virtual processors and utility priority. This dispatcher does
// relinquish unused vcpus after some time and reacquires them as needed.
#define DISPATCH_ATTR_INIT_ELASTIC_CONCURRENT_UTILITY(__n)  (dispatch_attr_t){0, 1, __n, DISPATCH_QOS_UTILITY, DISPATCH_PRI_NORMAL, NULL, 0}



// Creates a new dispatcher based on the provided dispatcher attributes.
extern dispatch_t _Nullable dispatch_create(const dispatch_attr_t* _Nonnull attr);

// Destroys the given dispatcher. Returns -1 and sets errno to EBUSY if the
// dispatcher wasn't terminated, is still in the process of terminating or there
// are still awaitable items available on which dispatch_item_await() should be
// called.
extern int dispatch_destroy(dispatch_t _Nullable self);


// Submits the dispatch item 'item' to the dispatcher 'self'. The item will be
// asynchronously executed as soon as possible. Note that the dispatcher takes
// ownership of 'item' until the item is done processing. Once an item is done
// processing the dispatcher either calls the 'retireFunc' of the item, if the
// item is not awaitable, or it enqueues the item on a result queue if it is
// awaitable. You are required to call dispatch_item_await() on an awaitable item.
// This will remove the item from the result queue and transfer ownership of the
// item back to you. 'flags' specifies whether the item is awaitable, etc.
extern int dispatch_item_async(dispatch_t _Nonnull self, int flags, dispatch_item_t _Nonnull item);

// Similar to dispatch_item_async(), except that this function blocks until the
// dispatched item has finished execution. Note that calling this function from
// an item that runs on the serial dispatcher 'self' deadlocks.
extern int dispatch_item_sync(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item);

// Waits for the execution of 'item' to finish and removes the item from the
// result queue. Note that this function does not call the 'retireFunc' of the
// item. You are expected to retire the item after dispatch_item_await() has
// returned and you no longer need access to the result data stored in 'item'.
// This function effectively transfers ownership of 'item' back to you. Returns
// -1 and sets errno to EINVAL if 'item' was not submitted as awaitable.
extern int dispatch_item_await(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item);


// Convenience function which creates a simple item to execute a function with
// a single argument asynchronously. The item is created, managed and retired by
// the dispatcher itself. The asynchronous function can not return a result. Use
// dispatch_sync() instead if you need a result back from the function.   
typedef void (*dispatch_async_func_t)(void* _Nullable arg);
extern int dispatch_async(dispatch_t _Nonnull self, dispatch_async_func_t _Nonnull func, void* _Nullable arg);


// A convenience function to synchronously execute a function on the dispatcher
// queue. The function may return an int size value. This value is returned as
// the dispatch_sync() result.
typedef int (*dispatch_sync_func_t)(void* _Nullable arg);
extern int dispatch_sync(dispatch_t _Nonnull self, dispatch_sync_func_t _Nonnull func, void* _Nullable arg);


// Dispatches the item to run after a 'wtp' delay or at the absolute time 'wtp'
// if 'flags' has the TIMER_ABSTIME flag set. The dispatcher takes ownership of
// item until that time. Once the item has executed, it's retire function will
// be called and ownership reverts back to the item.
extern int dispatch_item_after(dispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, dispatch_item_t _Nonnull item);

// Similar to dispatch_item_after(), except that the item is repeatedly executed
// every 'itp time units until it is canceled. 'itp' must be greater than 0.
extern int dispatch_item_repeating(dispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, const nanotime_t* _Nonnull itp, dispatch_item_t _Nonnull item);

// Convenience function to execute 'func' after 'wtp' nanoseconds or at the
// absolute time 'wtp' if 'flags' contains TIMER_ABSTIME.
extern int dispatch_after(dispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, dispatch_async_func_t _Nonnull func, void* _Nullable arg);

// Convenience function to repeatedly execute 'func'.
extern int dispatch_repeating(dispatch_t _Nonnull self, int flags, const nanotime_t* _Nonnull wtp, const nanotime_t* _Nonnull itp, dispatch_async_func_t _Nonnull func, void* _Nullable arg);


// Register the given item as a signal monitor with the dispatcher. The item
// will be scheduled every time the signal is sent to the dispatcher. Remove
// the signal monitor by canceling the item. The dispatcher takes ownership of
// the provided item until it is cancelled. Note that the item will run on one
// worker in a concurrent dispatcher. It will not be invoked multiple times at
// the same time.
extern int dispatch_item_on_signal(dispatch_t _Nonnull self, int signo, dispatch_item_t _Nonnull item);

// Registers the given item with an event source: a descriptor, a process event or a
// child process. The item is scheduled every time the source has an event for it. The
// source stays quiet from the time at which the item is scheduled until the item has
// finished. So the item never runs more than once at the same time, not even in a
// concurrent dispatcher.
//
// The dispatcher takes ownership of the item. Cancel the item to remove it. Always do
// this before you close its descriptor, even if the item itself closes it. The item
// stays with the dispatcher until you cancel it otherwise.
// An item for a child process is also retired after it has run if it has reaped the
// child. If somebody else reaps the child while the item is waiting, then the item stays
// with the dispatcher until you cancel it.
//
// The same source can be registered only once per dispatcher, but more than one
// dispatcher may register it. Returns 0 on success and -1 with errno set on failure.
// Fails with EBUSY if the item is already in use, EEXIST if the source is already
// registered and ETERMINATED if the dispatcher is terminating. See evm_cntl() for
// other errors.
//
// dispatch_item_on_fd(): 'events' is FD_EVT_READABLE and/or FD_EVT_WRITABLE. The item
// is also scheduled on a hangup or an error. It is scheduled again if it doesn't read
// all data. The same is true for a hangup: the item is scheduled again until it is
// cancelled. Use a descriptor with O_NONBLOCK set, since a different process may have
// taken the data in the meantime.
extern int dispatch_item_on_fd(dispatch_t _Nonnull self, int fd, unsigned int events, dispatch_item_t _Nonnull item);

// 'event' is a PROC_EVT_XXX code. The default action of the event is disabled while an
// item is registered.
extern int dispatch_item_on_proc_event(dispatch_t _Nonnull self, int event, dispatch_item_t _Nonnull item);

// 'pid' is a child process that was spawned with proc_spawnattr_setobserved(). The item
// is scheduled when the state of the child has changed. It should call proc_waitchild() with
// PROC_WAIT_NONBLOCKING to get the new state. The item is scheduled again if it doesn't.
extern int dispatch_item_on_child(dispatch_t _Nonnull self, pid_t pid, dispatch_item_t _Nonnull item);


// Convenience functions which execute 'func' every time a signal or an event arrives.
// They work like the dispatch_item_on_xxx() functions above, except that the item is
// created, managed and retired by the dispatcher itself. They are meant for simple cases.
// E.g. a function that stays registered for as long as the process is running.
//
// Note that dispatch_cancel() only looks at 'func' and 'arg' to find the registration. It
// doesn't know about the signal, descriptor, event or child. So use a different 'arg' for
// every registration of the same function if you want to cancel them one by one. Use the
// dispatch_item_on_xxx() functions if you need more control than this.
extern int dispatch_on_signal(dispatch_t _Nonnull self, int signo, dispatch_async_func_t _Nonnull func, void* _Nullable arg);
extern int dispatch_on_fd(dispatch_t _Nonnull self, int fd, unsigned int events, dispatch_async_func_t _Nonnull func, void* _Nullable arg);
extern int dispatch_on_proc(dispatch_t _Nonnull self, int event, dispatch_async_func_t _Nonnull func, void* _Nullable arg);
extern int dispatch_on_child(dispatch_t _Nonnull self, pid_t pid, dispatch_async_func_t _Nonnull func, void* _Nullable arg);


// Allocates a signal. If 'signo' is < 0 then the first available signal
// with lowest priority is allocated. The signal is allocated in the context of
// the dispatcher 'self'. If 'signo' is a valid signal number in the range of
// SIG_MIN to SIG_MAX and that signal isn't already allocated in the context
// of the dispatcher, then this signal is marked as allocated. The number of the
// allocated signal is returned on success and -1 otherwise. errno is set to
// EBUSY if no (or not the requested) signal is available and EINVAL if 'signo'
// is not a valid signal number. Note that 0 is a valid signal number.
// Signals are allocated on a per dispatcher basis since the semantic meaning of
// a signal is potentially different from dispatcher to dispatcher. A signal
// allocated by this function may be passed to some other API so that this API
// can then send the signal to the dispatcher. Use the dispatch_signal_target()
// function to get the vcpu group that should be targeted by the signal.
extern int dispatch_alloc_signal(dispatch_t _Nonnull self, int signo);

// Frees an allocated signal. Does nothing if 'signo' is < 0, the signal isn't
// allocated in the first place or it is the dispatcher's internal signal.
extern void dispatch_free_signal(dispatch_t _Nonnull self, int signo);

// Returns the vcpu group id that should be used in a sig_send() call to send a
// signal to the dispatcher. The signal should be sent with scope
// SIG_TARGET_VCPU_GROUP. Every worker of the dispatcher receives it. Use
// dispatch_send_signal() instead if you can.
extern vcpuid_t dispatch_signal_target(dispatch_t _Nonnull self);

// Sends the signal 'signo' to a single vcpu controlled by the dispatcher 'self'.
// 'signo' should have been allocated with the dispatch_alloc_signal() function.
// Calling this function is slightly preferred over the alternative of calling
// sig_send() and passing the vcpu group id of the dispatcher retrieved by
// calling dispatch_signal_target(). The reason is that this function is able to
// apply some optimizations to the signal sending process that sig_send() can not.
extern int dispatch_send_signal(dispatch_t _Nonnull self, int signo);

// Sends the signal 'signo' to all vcpus controlled by the dispatcher 'self'.
// Otherwise works like 'dispatch_send_signal()'.
extern int dispatch_broadcast_signal(dispatch_t _Nonnull self, int signo);


// Cancels a scheduled work item or timer and removes it from the dispatcher.
// Note that the work item or timer will finish normally if it is currently
// executing. However it will not get rescheduled anymore. The item is retired
// if it isn't awaitable. It is marked as cancelled and added to the result
// queue if it is awaitable.
extern void dispatch_cancel_item(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item);

#define DISPATCH_IGNORE_ARG ((void*)-1)

// Cancels the timer or item with the function 'func' and argument 'arg'. 'arg'
// is only taken into account if it isn't DISPATCH_IGNORE_ARG. This function
// first checks whether the currently executing item matches the function and
// argument. Then it checks pending timers, pending items, the items that are
// waiting for a signal or an event and finally the items that are executing on
// other workers. The first timer or item that matches the provided arguments is
// cancelled and any additional timers/items with matching arguments are not
// cancelled.
extern void dispatch_cancel(dispatch_t _Nonnull self, int flags, dispatch_item_func_t _Nonnull func, void* _Nullable arg);

// Returns true if the currently executing item is in cancelled state. Expects
// to be called from inside the item function.
extern bool dispatch_current_item_cancelled(void);

// Returns true if the given item is in cancelled state; false otherwise.
extern bool dispatch_item_cancelled(dispatch_t _Nonnull self, dispatch_item_t _Nonnull item);


// Returns a reference to the main dispatcher. There's exactly one main
// dispatcher per process. It is a serial queue and manages the main vcpu.
// Note that you must call the dispatch_run_main_queue() function on the main
// vcpu to make the main dispatcher work. The typical usage scenario is this:
// 
// dispatch_t main_q = dispatch_main_queue();
// dispatch_async(main_q, my_async_func, my_arg);
// dispatch_run_main_queue(main_q);
extern dispatch_t _Nonnull dispatch_main_queue(void);

// Returns a reference to the current dispatcher. The current dispatcher is the
// dispatcher that manages and owns the vcpu on which the caller is executing.
// Note that this function may return NULL. This happens when the vcpu is not
// owned by any dispatcher. This function will always return a valid dispatcher
// reference if called from inside an item function. The dispatcher in this case
// is the dispatcher on which the item is running.
extern dispatch_t _Nullable dispatch_current_queue(void);

// Returns a reference to the item that is currently executing on the caller's
// vcpu. This is the item for which the caller is doing work. Note that this
// function returns NULL if it is called from outside an item context. It will
// never return NULL if called from inside am item context.
extern dispatch_item_t _Nullable dispatch_current_item(void);


extern int dispatch_priority(dispatch_t _Nonnull self);
extern int dispatch_setpriority(dispatch_t _Nonnull self, int priority);

extern int dispatch_qos(dispatch_t _Nonnull self);
extern int dispatch_setqos(dispatch_t _Nonnull self, int qos);

extern void dispatch_concurrency_info(dispatch_t _Nonnull self, dispatch_concurrency_info_t* _Nonnull info);

extern int dispatch_name(dispatch_t _Nonnull self, char* _Nonnull buf, size_t buflen);


// Runs the main dispatcher. Note that this function must be called from the
// main vcpu. The process will be terminated if this function is called from
// any other vcpu. Call this function after you have submitted the necessary
// work items to the main dispatcher. See dispatch_main_queue() for how to do
// this. Note that this function will never return. Call exit() from a work
// item to terminate the process.
_Noreturn extern void dispatch_run_main_queue(void);


// Suspends the given dispatcher. Blocks the caller until all workers of the
// dispatcher have reached suspended state. This function may be called more
// than once. Each call increments a suspension count. The dispatcher will be
// resumed once the same number of dispatch_resume() calls have been made as
// dispatch_suspend(). A suspended dispatcher continues to queue work and timer
// requests but it will not process them until it is resumed. Returns 0 on
// success and -1 (errno set to ETERMINATED) if the dispatcher is in termination
// state or enters termination state while waiting. Returns -1 and errno set to
// EDEADLK if called from an item running on 'self'.
extern int dispatch_suspend(dispatch_t _Nonnull self);

// Resumes the given dispatcher once the suspension count hits 0.
extern void dispatch_resume(dispatch_t _Nonnull self);


#define DISPATCH_TERMINATE_CANCEL_ALL   0x01
#define DISPATCH_TERMINATE_AWAIT_ALL    0x02

// Initiates the termination of a dispatcher. Note that termination is an
// inherently asynchronous operation that may take a while. This function will
// never cancel an item that is currently in processing state. However it may
// cancel items that are still in pending state. Pass the
// DISPATCH_TERMINATE_CANCEL_ALL option in 'flags' if all still pending items
// should be canceled and not executed. Pass 0 if all pending items should be
// allowed to execute before the dispatcher completes termination. Note that the
// dispatcher will no longer accept new items as soon as this function returns.
// Any attempt to submit a new item to the dispatcher will be rejected with an
// ETERMINATED error. Note that you can not terminate the main dispatcher.
// Pass DISPATCH_TERMINATE_AWAIT_ALL in 'flags' to make this call block until
// all still executing work items have finished executing and the dispatcher has
// entered terminated state.
extern void dispatch_terminate(dispatch_t _Nonnull self, int flags);

// Blocks the caller until the dispatcher has completed termination. It is safe
// to call dispatch_destroy() on the dispatcher instance once this function has
// returned. Returns -1 and errno set to EDEADLK if called from an item running
// on 'self'.
extern int dispatch_await_termination(dispatch_t _Nonnull self);

__CPP_END

#endif /* _DISPATCH_H */
