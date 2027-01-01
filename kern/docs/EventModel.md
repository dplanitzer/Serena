# Signals, Events and the Event Monitor

**Status:** design agreed, 2026-12-26. Implemented 2026-12-27, see [EventModelPlan.md](EventModelPlan.md) for the details and the changes to the design.

This document describes how a Serena process learns about things that happen outside of its own code: a key press, data in a pipe, the termination of a child process, a request to quit. It is the basis for the decision whether to implement the model.

All points have been decided. Section 12 lists what has been deferred.

## Contents

1. [Goals](#1-goals)
2. [Overview](#2-overview)
3. [Signals](#3-signals)
4. [Process Control](#4-process-control)
5. [Process Events](#5-process-events)
6. [Descriptors](#6-descriptors)
7. [Child Processes](#7-child-processes)
8. [The Event Monitor](#8-the-event-monitor)
9. [libdispatch](#9-libdispatch)
10. [Kernel Implementation](#10-kernel-implementation)
11. [What Changes](#11-what-changes)
12. [Deferred Points](#12-deferred-points)

## 1. Goals

* **Correct:** no lost wakeups, and no state change that goes unnoticed because of bad timing.
* **Safe:** no information that belongs to one process is shared with another one by accident.
* **Fast:** low latency for games and multimedia. Waiting on many descriptors must scale for servers.
* **Easy to use:** a thread of execution can wait for everything it cares about with a single call.
* **Not POSIX:** POSIX ideas are used where they make sense and not for their own sake.

### Problems with the Current Design

* `SIG_XXX` mixes three different things: scheduler internals (`SIG_URGENT`), process control (`SIG_FORCE_QUIT`) and terminal events (`SIG_INTERRUPT`).
* There is no way to wait for descriptors at all. A program can only block in a read or poll.
* A blocking `proc_waitchild()` only wakes up if the caller has first routed `SIG_CHILD` to its own vcpu.
* `O_NONBLOCK` is stored in the handler, so two processes that share a descriptor change each other's blocking mode.

## 2. Overview

Every kind of notification has exactly one mechanism.

| Mechanism | Purpose | Scope | Payload |
|---|---|---|---|
| Signal | Wake up a vcpu | Inside a process, kernel to vcpu | None |
| Process control call | Terminate, suspend, resume a process | Between processes | None |
| Process event | Ask a process to do something | Between processes, kernel to process | Event code |
| Descriptor event | An I/O operation can make progress | Whoever holds the descriptor | Event flags, byte count |
| Child state | A child was suspended, resumed or terminated | Child to parent | Via `proc_waitchild()` |
| Custom event | Application defined | Inside a process | Id and two `intptr_t` |

The **event monitor** collects all of these, except for process control, which can't be observed or intercepted. One call, `evm_wait()`, waits for events and signals at the same time.

Two rules connect the parts:

* **IPC:** everything that can be shared between processes is a descriptor. A descriptor may however be private to its process, like the event monitor.
* **State, not history:** a source reports its current state. A client that is slow sees the latest state and not a backlog. Custom events are the only exception.

## 3. Signals

A signal is the lightest way to wake up a vcpu. It is a single bit in the vcpu's pending set. Sending a signal that is already pending has no effect.

### Rules

* Signals only target a vcpu or a vcpu group. They never target a process.
* A vcpu may send signals to vcpus in its own process.
* The kernel may send signals to user vcpus and to its own vcpus, including from an interrupt handler.
* User space can not send signals to kernel vcpus.

### Signal Numbers

| Number | Name | Available to |
|---|---|---|
| 31 | Abort | Kernel only |
| 30 | Urgent | Kernel only |
| 29 | Cancel (later) | Kernel only |
| 24 - 28 | Reserved | Kernel only |
| 0 - 23 | No system meaning | User space and drivers |

* Numbers start at 0, so `sig_bit(x)` is simply `1u << x`.
* A bigger number means a higher priority, like for vcpu priorities.

The privileged signals only describe *how* the vcpu is woken up. The reason is stored in the vcpu or process state, like today:

* **Abort:** breaks an abortable wait. The vcpu then relinquishes itself or terminates the process.
* **Urgent:** the vcpu enters the kernel at the next opportunity and looks at its state, e.g. a pending suspension. Suspension is counted, so it can not be a plain signal bit.
* **Cancel:** will break a single wait and leave the vcpu alive.

The privileged signals don't exist as far as user space is concerned:

* `sig_send()` returns `EINVAL` for them, like for any other invalid signal number.
* `sig_wait()` and `evm_wait()` return `EINVAL` if the set contains one.
* `sig_pending()` leaves them out.

### Header Files

`<kpi/signal.h>` defines everything that the kernel shares with user space:

```c
typedef uint32_t sigset_t;

#define SIGSET_SIZE     32

#define SIG_MIN         0
#define SIG_MAX         23

#define sig_bit(__signo) (((sigset_t)1) << (__signo))
```

`<kern/signal.h>` adds the definitions that only the kernel knows about:

```c
#define SIG_PRIV_MIN    24
#define SIG_PRIV_MAX    31

#define SIG_ABORT       31
#define SIG_URGENT      30
#define SIG_CANCEL      29
```

* `SIG_MAX` has the same value everywhere. The kernel doesn't redefine it, because its meaning would then depend on which header files a source file includes.
* Kernel code uses `SIG_MAX` to validate a signal number that comes from user space, and `SIG_PRIV_MAX` where privileged signals are allowed, e.g. in `vcpu_send_signal()`.
* `sigset_t` always has 32 bits, no matter what the word size of the machine is. 24 free signals are enough. A set that is only read is therefore passed by value.

### API

```c
extern int sig_send(int target, id_t id, int signo);
extern int sig_wait(sigset_t set, int flags, const nanotime_t* _Nullable wtp, sigset_t* _Nonnull out_sigs);
extern int sig_pending(sigset_t* _Nonnull set);
```

* The remaining targets are `SIG_TARGET_VCPU` and `SIG_TARGET_VCPU_GROUP`. The latter sends the signal to every member of the group.
* `SIG_TARGET_VCPU_GROUP_ASAM` is removed. Signals are meant for specialized high performance code, e.g. an audio playback loop, and this code is typically executed by a single, known vcpu.
* `sig_wait()` returns **all** pending signals that are in `set` and consumes them.
* The caller owns every signal in `out_sigs`. Handling one and dropping the rest loses signals. This has to be stated clearly in the header file.
* `sig_route()` is removed.

Signal 0 is a valid signal. Code that uses 0 as "no signal" must use -1 instead, e.g. `dispatch_alloc_signal()`.

## 4. Process Control

Terminating, suspending and resuming a process are plain system calls. They can not be intercepted.

```c
extern int proc_terminate(pid_t pid);
extern int proc_suspend(pid_t pid);
extern int proc_resume(pid_t pid);
```

The functions exist today as wrappers around `sig_send()`. The permission rule stays the same: the caller must be root or run as the same user as the target.

## 5. Process Events

A process event is a request from a terminal, `systemd` or another process. The receiver may handle it. The kernel executes a default action otherwise.

```c
extern int proc_sendevent(int target, pid_t id, int event);
```

`target` selects a process, the children of a process, the parent, a process group or a session, like the process level signal targets do today. The permission rule is the same as for process control. Events that the kernel generates always go through.

### Event Codes

| Event | Default action | Sent today |
|---|---|---|
| `PROC_EVT_INTERRUPT` | Terminate | Terminal, shell |
| `PROC_EVT_QUIT` | Terminate | Terminal |
| `PROC_EVT_SUSPEND` | Suspend | Terminal |
| `PROC_EVT_RESUME` | Resume, always executed | `proc_resume()` |
| `PROC_EVT_TTY_SIZE` | Ignore | Terminal |
| `PROC_EVT_CPU_LIMIT` | Terminate | Nobody, deferred |
| `PROC_EVT_BKG_READ` | Suspend | Terminal |
| `PROC_EVT_BKG_WRITE` | Suspend | Terminal, if `TTY_BKG_WRITE` is set |
| `PROC_EVT_LOGOUT_REQUEST` | Ignore | Shell (temporary) |
| `PROC_EVT_SHUTDOWN_REQUEST` | Ignore | Shell (temporary) |

* `PROC_EVT_RESUME` is the counterpart to `PROC_EVT_SUSPEND`. Sending it does the same as calling `proc_resume()`. The process is always resumed, whether a monitor has registered the event or not. The monitors are told in addition, so that a full-screen program can redraw.
* `PROC_EVT_TTY_SIZE` is sent by the terminal to the foreground process group when its screen size has really changed. The receiver calls `tty_bounds()` to get the new size. A program that wasn't in the foreground at that time has to check the size when it returns to the foreground.
* `PROC_EVT_BKG_READ` and `PROC_EVT_BKG_WRITE` are sent to the process group of a program that tries to read from or write to its terminal while another group is in the foreground. The terminal flags `TTY_BKG_READ` (on by default) and `TTY_BKG_WRITE` (off by default) control this. See `tty_setflags()`.
  * The program never receives input that is meant for the foreground group, whether it has registered the event or not. The read waits until the group of the program is in the foreground, or fails with `EAGAIN` if the descriptor is non-blocking.
  * Nothing happens if there is no foreground group. A shell should therefore stay the foreground group while the user enters a line. It turns the hot keys off if it wants to receive all keys.
  * A program that monitors the terminal is still told that there is input. It finds out that the input isn't meant for it when it reads.
  * A suspended program that is resumed in the background while it is still inside of the read isn't suspended again right away. It waits, and the event is sent again once there is new input or the foreground group changes.
* `PROC_EVT_CPU_LIMIT` is defined, but the code that sends it comes later.
* There is no replacement for `SIG_LOGOUT`. The user `systemd` will eventually end a session by sending `PROC_EVT_QUIT` to every process in it. It then waits for some time and calls `proc_terminate()` on those that are still alive.
* The two request events replace the `SIG_USER_1` and `SIG_USER_2` signals that the shell sends to the session leader. They go away once message ports exist.

### Delivery

* An event monitor is the only way to receive process events. There are no routes to a vcpu.
* The default action is executed if no monitor in the process has registered the event. A registration that is currently disabled still counts as registered. `PROC_EVT_RESUME` is the only exception.
* Every monitor that has registered the event receives it. Monitors do not steal events from each other. Libraries that were written independently can therefore listen for the same event in the same application.
* An event is a single bit per registration. Sending an event that hasn't been picked up yet has no effect.
* A process that has handled `PROC_EVT_SUSPEND` and still wants to be suspended calls `proc_suspend()` on itself.

### C Library

* `signal()` creates its own event monitor and vcpu when the first handler for `SIGINT` or `SIGTERM` is installed. Going back to `SIG_DFL` removes the registration, which restores the default action.
* `raise()` calls an installed handler directly, like today, because C requires that the handler has finished before `raise()` returns.
* `raise()` uses `proc_sendevent()` for the default action of `SIGINT` (`PROC_EVT_INTERRUPT`) and `SIGTERM` (`PROC_EVT_QUIT`).

## 6. Descriptors

### Events

| Event | Meaning | Reported |
|---|---|---|
| `FD_EVT_READABLE` | A read makes progress | If requested |
| `FD_EVT_WRITABLE` | A write makes progress | If requested |
| `FD_EVT_HANGUP` | The other end was closed | Always |
| `FD_EVT_ERROR` | The descriptor has failed | Always |

A regular file or directory is always ready. Registering one fails.

A pipe reports `FD_EVT_HANGUP` at the read end once all write ends are closed and `FD_EVT_ERROR` at the write end once all read ends are closed. A terminal reports `FD_EVT_HANGUP` to the program once its controller is gone. `FD_EVT_READABLE` with a byte count of 0 means that the next read returns an EOF.

### Byte Thresholds

A pipe registration may contain the minimum number of bytes that must be readable or writable before the event is reported. This avoids unnecessary wakeups.

* Hangup and error are reported no matter how many bytes are available. A reader would otherwise never see the last few bytes before the end of the data.
* The default is 1 byte for reading and `PIPE_BUF` bytes for writing. A write of up to `PIPE_BUF` bytes is all or nothing, so a smaller default would report "writable" while the write still fails with `EAGAIN`.
* A threshold that is bigger than the capacity of the pipe fails with `EINVAL`.

### Pipe Capacity

`PIPE_BUF` and the capacity of a pipe are two different things, although both are 512 bytes today:

* `PIPE_BUF` is the biggest write that is guaranteed to be atomic. It stays at 512 bytes.
* The *capacity* is the size of the buffer inside the pipe. It becomes 1024 bytes on the Amiga.

A pipe is reported as writable once `PIPE_BUF` bytes are free. If the capacity were the same number, then this would only be the case when the pipe is completely empty. The reader would have nothing to do until the writer has filled the pipe again. With 1024 bytes there can still be up to 512 bytes left for the reader when the writer is woken up.

A bigger capacity would be faster, but Serena is supposed to run on machines with as little as 1 MB of memory. The plan is to raise it to 4 KB once virtual memory is introduced.

### `O_NONBLOCK`

`O_NONBLOCK` becomes a flag of the descriptor, like `O_PERSISTEXEC`. A parent and a child can use the same pipe or terminal, one in blocking and the other in non-blocking mode.

* The handler doesn't know through which descriptor it was called. The descriptor flags are therefore passed to its `read()`, `write()` and `control()` methods.
* A descriptor that was created with a dup, pass or share operation starts out in blocking mode, just like its `O_PERSISTEXEC` is clear.
* `proc_exec()` clears `O_NONBLOCK` and `O_PERSISTEXEC` on the descriptors that survive. The new program expects a blocking stdin, and a descriptor should only survive the next exec if the new program asks for it. The kernel doesn't clear `O_PERSISTEXEC` today. libc sets the flag on the standard descriptors before every exec, so nothing depends on the old behavior there.
* `O_APPEND` stays in the handler, next to the shared file position.

"Readable" is a hint and no guarantee: another process may have read the data in the meantime. An event driven program should therefore always use non-blocking descriptors.

### Private Descriptors

A handler class can declare that its descriptors are private to the process.

* Passing or sharing such a descriptor in `proc_spawn()` fails.
* Setting `O_PERSISTEXEC` fails, so `proc_exec()` always closes it.
* Creating a second descriptor with a dup operation fails. Closing the descriptor therefore always shuts down the object behind it.

The event monitor is the first private descriptor.

## 7. Child Processes

### Observed Children

A child is auto-reaped by default: it disappears when it terminates and its parent is not told about it. A parent that cares sets an attribute before it spawns the child:

```c
extern void proc_spawnattr_setobserved(proc_spawnattr_t* _Nonnull attr, bool flag);
```

| | Default | Observed |
|---|---|---|
| Reported by `proc_waitchild()` | No | Yes |
| Can be registered with a monitor | No | Yes |
| After termination | Gone right away | Kept until `proc_waitchild()` has returned the state |

* The flag is stored in the child process and can't be changed later.
* The pid of a child that isn't observed may be reused at any time after it has terminated. Don't store it.

### `proc_waitchild()`

This function was called `proc_wait()` when this document was written. Its constants started with `WAIT_`.

* It only looks at observed children. It returns `ECHILD` if there is none that matches.
* It blocks on a condition variable that the child signals. `SIG_CHILD` goes away and no setup is needed.
* It returns the most recent state change and the reason for it. A quick suspend and resume may be reported as a single change.

`WAIT_REASON_SIGNALED` no longer makes sense. It is replaced by the following reasons.

| Reason | Meaning | Extra information |
|---|---|---|
| `PROC_REASON_FORCED` | `proc_terminate()`, `proc_suspend()` or `proc_resume()` | None |
| `PROC_REASON_EVENT` | Default action of a process event | Event code |

`PROC_REASON_EXITED` and `PROC_REASON_EXCEPTION` stay the same.

### Monitor and `proc_waitchild()`

A monitor only reports that child X has a state change. The program then calls `proc_waitchild()` with `PROC_WAIT_NONBLOCKING` to get the state. This is the same pattern as "readable" followed by a read.

The event source is the single source of truth for its data. The monitor just says that it is worth looking at. There is only one place that consumes the state and reaps the child.

### Process Groups

A parent has to mark every group member that it wants to observe when it spawns it. The group id in `proc_waitchild()` is just a filter: "tell me about the most recent state change of any observed child in group X".

A process group exists as long as it has a member. A shell must observe every process in a pipeline. Otherwise the first process could exit and disappear before the second one is spawned. The spawn would then fail with `ESRCH` because the group no longer exists.

## 8. The Event Monitor

An event monitor is a private descriptor. It is closed with `fd_close()`.

### API

```c
// Source types
#define EVM_SRC_FD      1   // 'id' is a descriptor
#define EVM_SRC_PROC    2   // 'id' is a PROC_EVT_XXX code
#define EVM_SRC_CHILD   3   // 'id' is the pid of an observed child
#define EVM_SRC_CUSTOM  4   // Posted with evm_post(). Needs no registration

// evm_cntl() operations
#define EVM_OP_ADD      1   // Register the source and enable it
#define EVM_OP_REMOVE   2   // Remove the registration
#define EVM_OP_ENABLE   3   // Enable a one-shot source again after its event was delivered

// evm_change flags
#define EVM_FLAG_ONESHOT    0x01    // Disable the source when its event is delivered

typedef struct evm_change {
    int                 op;
    int                 type;
    int                 id;
    unsigned int        flags;          // EVM_FLAG_XXX
    unsigned int        events;         // FD_EVT_XXX
    size_t              min_read;       // 0 means default
    size_t              min_write;      // 0 means default
    void* _Nullable     context;
} evm_change_t;

typedef struct evm_event {
    int                 type;
    int                 id;
    unsigned int        events;         // FD_EVT_XXX
    intptr_t            data[2];        // fd: readable and writable byte count. Custom: payload
    void* _Nullable     context;        // From the registration. NULL for custom events
} evm_event_t;

// Creates a monitor that can queue up to 'post_capacity' custom events.
extern int evm_create(size_t post_capacity);

// Applies the changes in order. Stops at the first one that fails. Returns the
// number of applied changes, or -1 if the first one failed.
extern int evm_cntl(int d, const evm_change_t* _Nonnull changes, size_t count);

// Waits for events and signals.
extern int evm_wait(int d, evm_event_t* _Nonnull events, size_t max_events,
                    sigset_t sigs, sigset_t* _Nullable out_sigs,
                    int flags, const nanotime_t* _Nullable wtp);

// Queues a custom event.
extern int evm_post(int d, int id, intptr_t arg0, intptr_t arg1);
```

### Waiting

* `evm_wait()` returns as soon as there is at least one event or one signal from `sigs`. It returns both if both are available, so neither can hide the other.
* The result is the number of events. It is 0 if only signals have arrived.
* A `sigs` value of 0 means that the caller isn't interested in signals. `out_sigs` may only be `NULL` in this case. The call fails with `EINVAL` otherwise, because a signal would get lost.
* `out_sigs` follows the same rule as `sig_wait()`: the caller owns every signal in it.
* The timeout works like in `sig_wait()`: a duration by default, an absolute time with `TIMER_ABSTIME`, and `NULL` for no timeout. The error is `ETIMEDOUT`. A duration of 0 polls.
* Any number of vcpus may wait on the same monitor. An event of a one-shot source is delivered to exactly one of them.

### Triggering

Sources are **level-triggered**. The kernel checks the state of a source right before it delivers the event, and drops the event if the condition no longer holds.

By default, a source is reported by every `evm_wait()` call for as long as it is ready. A single call returns a source just once if nobody else is waiting. This is the right mode if a single vcpu waits on the monitor, and it needs just one system call per event.

A **one-shot** source (`EVM_FLAG_ONESHOT`) is disabled when its event is delivered. It stays quiet until the program enables it again with `EVM_OP_ENABLE`. Two vcpus can therefore never handle the same descriptor at the same time. An enable operation checks the current state, so nothing is lost in between. A program should request this mode if more than one vcpu waits on the same monitor.

One-shot is not the default, because GUI and terminal applications are expected to use a serial dispatcher. Concurrent dispatchers are mostly meant for compute bound work.

* A process event that arrives while its source is disabled is remembered and delivered after the enable.
* A registration checks the current state too. A child that has terminated before the registration is reported right away.
* Edge triggering may be added later if there is a real need for it. See [Possible Future Directions](EventModelPlan.md#possible-future-directions).

### Lifetime

* A registration belongs to the descriptor and not to the handler. It goes away when the descriptor is closed, replaced by a dup operation or passed to a child. Sharing a descriptor doesn't affect the registration of the parent.
* A child registration goes away when the child is reaped.
* The combination of type and id can be registered once per monitor. A second attempt fails with `EEXIST`. A source may be registered with several monitors.
* No `evm_wait()` call returns an event for a source once its removal has completed. However, another vcpu may still hold an event that it has received earlier. The program must not free `context` before it knows that this isn't the case. libdispatch takes care of this for its clients.

### Custom Events

They allow a program to build its main loop around a monitor and to send itself messages like "quit" or "reload the preferences".

* The queue is bounded, and its memory is allocated when the monitor is created.
* `evm_post()` never blocks and never drops an event silently. It returns `EAGAIN` if the queue is full.
* Custom events are taken from the queue in the order in which they were posted.
* They stay inside the process, so a pointer is a valid payload.
* Closing the monitor discards queued events. The program is responsible for memory that they point to.

### Fairness

* Ready sources are reported in round-robin order. A busy descriptor goes to the end of the line after it was reported.
* The custom event queue takes one turn in this order, like any other source.
* The monitor knows who is waiting for what. This allows us to add priorities for sources later.

### Example

```c
int d = evm_create(8);
evm_change_t chg[2] = {
    {.op = EVM_OP_ADD, .type = EVM_SRC_FD, .id = fd, .events = FD_EVT_READABLE},
    {.op = EVM_OP_ADD, .type = EVM_SRC_PROC, .id = PROC_EVT_INTERRUPT}
};
bool done = false;

fd_setflags(fd, FD_FOP_ADD, O_NONBLOCK);
evm_cntl(d, chg, 2);

while (!done) {
    evm_event_t evt;

    if (evm_wait(d, &evt, 1, 0, NULL, 0, NULL) != 1) {
        break;
    }

    switch (evt.type) {
        case EVM_SRC_FD:
            done = !read_input(fd);     // false on EOF
            break;

        case EVM_SRC_PROC:
            done = true;
            break;
    }
}
fd_close(d);
```

## 9. libdispatch

Applications are expected to use a dispatcher and not the monitor itself.

```c
extern int dispatch_item_on_fd(dispatch_t _Nonnull self, int fd, unsigned int events, dispatch_item_t _Nonnull item);
extern int dispatch_item_on_proc_event(dispatch_t _Nonnull self, int event, dispatch_item_t _Nonnull item);
extern int dispatch_item_on_child(dispatch_t _Nonnull self, pid_t pid, dispatch_item_t _Nonnull item);
```

* `dispatch_on_fd()`, `dispatch_on_proc()`, `dispatch_on_child()` and `dispatch_on_signal()` do the same for a plain function with an argument. The dispatcher owns the item, like it does for `dispatch_async()`. `dispatch_cancel()` finds the registration by its function and argument.
* The dispatcher creates its monitor when the first of these functions is called.
* An item never runs twice at the same time. A dispatcher with a `maxConcurrency` of 1 gets this for free, because its only worker doesn't wait for events while it executes an item. All others register their sources as one-shot and enable them again after the item has finished.
* Child sources are always one-shot. The dispatcher finds out that a child was reaped when it tries to enable the source again, and retires the item.
* An item for a descriptor has to be cancelled before the descriptor is closed.
* Workers of a dispatcher without a monitor use `sig_wait()`. All others use `evm_wait()` with the signals of the dispatcher.
* `dispatch_item_on_signal()` stays for vcpu signals.
* `dispatch_send_signal()` selects the worker itself, since `SIG_TARGET_VCPU_GROUP_ASAM` is gone. The dispatcher knows which workers are idle. A worker must check for pending signals before it relinquishes itself, because they would be lost otherwise.
* Code outside of the dispatcher should use `dispatch_send_signal()` too. Sending a signal to the vcpu group of a concurrent dispatcher wakes up every worker.
* The dispatcher doesn't need custom events. `dispatch_async()` does the same job.

Two problems have to be solved here. The first one is part of this work and the second one is deferred:

* **All workers are busy.** Nobody is waiting on the monitor, so nobody notices that an event has arrived, although the dispatcher may be allowed to start another worker. The last waiting worker must therefore start a new one before it executes an item, as long as the concurrency limit permits it.
* **Starvation by work items.** A worker with a full queue never gets to call `evm_wait()`. It should check the monitor after a certain number of items. One idea is a function `evm_pending(int d, int mask)` with the masks `EVM_MASK_EVENTS` and `EVM_MASK_SIGNALS`. It only tells the worker whether something is pending, so that the work loop stays as it is. The worker can then skip the remaining items and go straight to `evm_wait()`.

## 10. Kernel Implementation

This section shows how the model can be built on what the kernel has today.

### Waiting for Events and Signals

* The monitor has a wait queue. `evm_wait()` waits on it with `wait_sigs` set, exactly like `vcpu_sigwait()` does with the wait queue that it is given.
* A signal finds the vcpu through its `waiting_on_wait_queue`. The sender needs no knowledge of the monitor.
* A posted event wakes one waiter.
* **Passing the wakeup on:** a vcpu that was woken up for an event may leave without it, because it was aborted, has timed out or its buffer was full. It must wake the next waiter if there are still ready sources. The event would otherwise be stuck.

### Posting

* Sources call a small function that marks the registration as ready, adds it to the ready list and wakes a waiter. It runs with preemption disabled and takes no locks, so that it can be called while the source holds its own lock.
* It accepts a priority boost, like `cnd_broadcast_with_boost()`. HID events need it.
* A post only means "look at this source". The actual state is checked by the waiter.

### Lock Order

The waiter must not hold any monitor lock while it queries a source. Sources post while holding their own lock, so a deadlock would be possible otherwise. The waiter takes a registration from the ready list, drops the monitor lock, queries the source and then either delivers or drops the event. A use count keeps the registration alive during this time.

### Handlers

The `Handler` class gets two new methods:

* Return the event source, which is the list of observers. This also checks the byte thresholds. The default says that the handler can't be monitored.
* Query the current events, with byte thresholds and byte counts as applicable.

The monitor adds itself to the event source and removes itself from it.

A registration doesn't own a reference to the handler. It would otherwise keep the end of a pipe open. The slot in the descriptor table is marked as monitored, so that closing an ordinary descriptor doesn't get slower.

### Child State

* The state of a child, the search for a matching child and the wait on the condition variable are all covered by the process manager lock. A state change can't fall into the gap between the search and the wait.
* **The dying vcpu reaps its process itself** if the child isn't observed. The parent may never enter the kernel and thus can't be relied on. The vcpu has already detached itself from the process at this point.
* **Termination of a parent:** it clears the observed flag of all children, reaps those that have already terminated, terminates the rest and then waits until its list of children is empty.

### Signals

`sig_send()` takes the process lock and searches the list of vcpus today. It needs a direct lookup from id to vcpu to be the fastest primitive in the system.

### Key Repeat

Key repeats are generated inside of the timed wait of the reader today. A program that waits on a monitor isn't in this wait, so the repeats would stop.

* The reader continues to generate the repeats when it asks for the next event.
* A timer only posts "readable" to the monitor when the next repeat is due.
* The timer is armed when the monitor checks the reader and finds nothing to read while a key is repeating.

Repeats are therefore never queued. A program that stops reading costs one timer shot and can't fill up the event queue.

### Kernel Timers

A simple timer service replaces the timers of `kdispatch`, which has been removed in the meantime. A dedicated high-priority vcpu manages the timer queue and executes the callbacks.

```c
typedef void (*IOTimerFunc)(void* _Nullable context);

extern errno_t IOTimer_Create(IOTimerFunc _Nonnull func, void* _Nullable context, IOTimerRef _Nullable * _Nonnull pOutSelf);
extern void IOTimer_Destroy(IOTimerRef _Nullable self);

extern void IOTimer_Schedule(IOTimerRef _Nonnull self, const nanotime_t* _Nonnull deadline);
extern bool IOTimer_Cancel(IOTimerRef _Nonnull self);
```

* Creating a timer and scheduling it are separate steps. Scheduling can't fail, which matters for things like turning off a floppy motor.
* Scheduling a timer that is already scheduled moves it to the new deadline.
* `IOTimer_Cancel()` waits for a callback that is currently executing. It must not be called from the callback itself or while holding a lock that the callback takes.
* Callbacks must be short and must not block. Most of them should just send a signal to the vcpu of their driver.

## 11. What Changes

### Replacements

| Today | New |
|---|---|
| `SIG_FORCE_QUIT`, `SIG_FORCE_STOP`, `SIG_CONTINUE` | `proc_terminate()`, `proc_suspend()`, `proc_resume()` |
| `SIG_INTERRUPT`, `SIG_QUIT`, `SIG_STOP` | `PROC_EVT_XXX` |
| `SIG_WIN_CHANGE`, `SIG_CPU_LIMIT`, `SIG_BKG_READ`, `SIG_BKG_WRITE` | `PROC_EVT_XXX`. `SIG_WIN_CHANGE` is called `PROC_EVT_TTY_SIZE` |
| `SIG_LOGOUT` | Removed |
| `SIG_CHILD` | `proc_waitchild()` and `EVM_SRC_CHILD` |
| `SIG_URGENT` | Privileged signal 30 |
| `SIG_TARGET_VCPU_GROUP_ASAM` | Removed |
| `SIG_USER_1` - `SIG_USER_16` | Signals 0 - 23 |
| `sig_route()` | `evm_cntl()` |
| Process level targets of `sig_send()` | `proc_sendevent()` |

### Affected Components

| Component | Change |
|---|---|
| Kernel: `sched`, `process`, `syscall`, `security` | Signals, process events, child state, monitor |
| Kernel: `handler`, `ipc`, `terminal`, `driver/hid` | Descriptor flags, readiness, observers |
| Kernel: `kdispatch`, `gdc_copper.c`, `gdc_display.c`, `IOHIDManager.c` | New signal numbers and sets |
| libc | `sig_xxx()`, `signal()`, `raise()`, `system()`, `proc_xxx()`, new `evm_xxx()` |
| libdispatch | Workers, new item types |
| `shell` | Foreground wait, observed children, logout and shutdown requests |
| `systemd` | Observed children, user session loop |
| `status`, `snake` | Interrupt handling |
| Tests | `ctest`, libdispatch tests |

### Implementation Plan

See [EventModelPlan.md](EventModelPlan.md).

### Not Part of This Work

* Message ports. They will be descriptors and will work with the monitor without changes to the model.
* Vertical blank and frame events from the graphics driver. They are useful for games and can be added as a descriptor event.
* Edge triggering, source priorities and the cancel signal.
* The removal of `kdispatch`. This was done later, see [DiskDriverPlan.md](DiskDriverPlan.md).

## 12. Deferred Points

* **Enabling a source** costs one system call per event, unless several changes are combined. `evm_wait()` could accept a list of changes too. We measure first.
* **Starvation by work items** in libdispatch, and `evm_pending()`. (Section 9)
* **A sender** for `PROC_EVT_CPU_LIMIT`. (Section 5)
* **A pipe capacity of 4 KB**, once virtual memory is introduced. (Section 6)
* **Ending a user session** with `PROC_EVT_QUIT` and `proc_terminate()`. (Section 5)
