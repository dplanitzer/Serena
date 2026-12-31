# Event Model: Implementation Plan

**Status:** 2026-12-27. All steps are done and tested.

This is the plan for implementing the design in [EventModel.md](EventModel.md). The design document says *what* we build and *why*. This document says in which order, in which files and how we check the result.

## Rules for Every Step

* Every step leaves a system that boots, lets a user log in and runs all existing tests. It ends with at least one commit.
* The old mechanism is only removed when nobody uses it anymore. New and old exist side by side until step 7.
* The system call interface changes several times. The ROM and the boot disk must always come from the same build.
* New system calls first use the free slots `SC_unused_4`, `SC_unused_6`, `SC_unused_7` and `SC_unused_8`. Further ones are added in front of `_SC_COUNT`.
* The debug kernel is 233,404 bytes and the ROM is 262,144 bytes (build from 2026-12-25). That leaves about 28 KB. The size is checked after every step.

## Overview

| Step | Content | Visible result | Risk |
|---|---|---|---|
| 1 | Descriptor flags, pipe capacity | `O_NONBLOCK` is no longer shared | Low |
| 2 | Child state and auto-reap | `proc_waitchild()` works without a signal route | Medium |
| 3 | Signal sets and event monitor core | `evm_wait()` with custom events and signals | **High** |
| 4 | Descriptor sources, kernel timers | Wait for pipes, terminals and HID | **High** |
| 5 | Child sources, process control, process events | All sources exist | Medium |
| 6 | libdispatch | Items for descriptors, children, process events | Medium |
| 7 | Switch over | Terminal, shell, `systemd`, libc use the new model | **High** |
| 8 | Cleanup and renumbering | Old signals are gone | Medium |

This refines the order in the design document in one point. `snake` receives Ctrl-C through its dispatcher, so libdispatch has to support process events before the terminal starts to send them. The switch is therefore a step of its own after libdispatch.

## Lock Order

The current code already takes these locks in this order:

* process manager → process
* process → handler table (`pipe_create()`, `Process_ApplyActions()`)

The new code follows these rules:

1. A source lock is the lock that protects the state of a source: the pipe, terminal or HID manager lock for descriptors, the process manager lock for child state. Process events don't need one, because an event is just a flag in the registration.
2. Allowed: handler table → monitor. Allowed: handler table → source lock of a descriptor.
3. **Nobody takes any other lock while holding the monitor lock.** Child sources would otherwise create the cycle monitor → process manager → process → handler table → monitor.
4. Nobody takes the handler table lock or a monitor lock while holding a source lock.
5. Posting an event is allowed while holding any lock, because it only disables preemption. It never does an immediate context switch (`WAKEUP_NO_IMMED_CSW`), because the woken vcpu would run into the lock that the poster holds.

Process events can't use the process lock, because rule 4 would then be violated by `pipe_create()`. A leaf lock like the existing `fs_mtx` avoids the problem.

## Step 1: Descriptor Flags and Pipe Capacity

### Changes

* `Handler.h`: `O_SLOTMASK` becomes `O_PERSISTEXEC | O_NONBLOCK`. Both fit into the existing `uint8_t` of `fd_slot_t`.
* `Handler.h`: `read()` and `write()` get an additional parameter with the descriptor flags. All handler classes in `kern/src/handler` and the callers in `ldr_gemdos.c`, `proc_img.c` and `tools/diskimage/dd` are adapted. Only the pipe, terminal, terminal controller and HID handlers look at it. `control()` stays as it is, because no command depends on these flags.
* `HandlerTable_CopyHandler()` also returns the descriptor flags. The handler and the flags must be read in the same critical section.
* `HandlerTable_CloseHandlersOnExec()` clears the flags of the descriptors that survive. It is only called once the exec can no longer fail. This is correct and must stay this way.
* `sys_pipe.c`: a new constant for the capacity, 1024 bytes. `PIPE_BUF` stays at 512.
* Comments that describe the old behavior: `Handler.h`, `HandlerTable.h`, `serena/fd.h`, `__config_termin.c` in libflowterm, `login.c`.

`fs_open()` needs no change. It already passes the open flags on to the handler table.

`login` opens the terminal three times so that stdin and stdout don't share flags. This is no longer necessary, but it doesn't hurt. We leave it alone.

### Tests

* New ctest `fd_flags`: a dup starts out blocking, the flag of one descriptor doesn't affect the other, `fd_flags()` returns the combined flags.
* New ctest `fd_share`: a parent sets `O_NONBLOCK` on a pipe and shares it with a child. The child still blocks.
* New ctest `fd_exec`: both flags are clear after `proc_exec()`.
* New ctest `pipe_capacity`, and the existing `pipe` and `pipe2` tests.
* By hand: `status`, `snake`, the line editor of the shell.

## Step 2: Child State and Auto-Reap

### Changes

* `kpi/proc_spawn.h`: flag `_SPAWN_OBSERVED`. libc: `proc_spawnattr_setobserved()` and `proc_spawnattr_observed()`.
* `ProcessPriv.h`: `is_observed` and the condition variable `child_cnd` in `proc_rel_t`, which belongs to the process manager and is protected by its lock. The flag can't be one of the process flags, because those are protected by the lock of the process.
* `ProcessManager.c`: the search for a matching child ignores children that aren't observed. A new function does the search and the wait under the process manager lock.
* `sys_proc.c`: `proc_waitchild()` calls this function. `Process_WaitForState()` is removed.
* All programs that wait for a child set the attribute: `Interpreter.c`, `system_manager.c`, `user_manager.c`, `system.c`, and the tests in `proc_tests.c` and `term_tests.c`.
* `sig_route()` calls for `SIG_CHILD` are removed, except in `user_manager.c`. It waits for its shell and for logout requests at the same time. The kernel keeps sending `SIG_CHILD` for observed children until step 7.

### Suspend and Resume

The child sets its state under its own lock, drops the lock, takes the process manager lock and wakes up the parent. The parent holds the process manager lock from the search until it is on the wait queue. A state change is therefore either found by the search or followed by a wakeup.

A vcpu that suspends its own process is no longer suspended right in the middle of this. This had two bugs:

* A parent that resumed the child very quickly did so before the vcpu was suspended. The vcpu then went to sleep forever.
* `_proc_resume()` waited for the suspension while holding the lock of the child. The child was able to wait for the process manager lock at this time, while a parent in `proc_waitchild()` held this lock and waited for the lock of the child.

All vcpus, including the calling one, are now suspended at the end of their system call (`vcpu_suspend_deferred()`). A resume that happens earlier simply cancels the suspension.

### Termination

The order above isn't good enough here. The parent could find the terminated child, reap it and free it before the child has taken the process manager lock. The dying vcpu therefore does the following in one go:

1. Take the process manager lock and then the lock of the process.
2. Detach the vcpu and set the state to terminated.
3. Drop the lock of the process.
4. If the process is not observed or its parent is terminating: remove it from the process manager.
5. Wake up the parent.
6. Drop the process manager lock.
7. If the process was removed in 4: release the reference of the process manager.

### Termination of the Parent

`_proc_terminate_and_reap_children()` is replaced by `ProcessManager_TerminateChildren()`:

1. Go through the children one by one. Clear the observed flag. Reap the child if it has already terminated and terminate it otherwise. The process manager lock is dropped while a child is terminated.
2. Wait on `child_cnd` until the list of children is empty. This wait can not be aborted.

This needs no memory and no permission check. The old code would have waited forever if it had run out of memory or if a child ran as a different user.

New children can't appear, because all other vcpus of the process are already gone at this point.

### Tests

* A child that isn't observed: `proc_waitchild()` returns `ECHILD`, and the pid disappears from `host_processes()`.
* An observed child that exits before, during and after the start of the wait.
* `proc_waitchild()` from a vcpu that isn't the main vcpu. This is broken today.
* Two vcpus that wait for different children at the same time.
* Suspend, resume, and a quick sequence of both.
* A parent that exits with running, suspended and already terminated children, observed and not observed.
* Stress test: run a small command 100 times. The number of processes must return to the old value. There is no way to check the amount of free memory from user space yet.
* By hand: logout, shutdown, killing `consoled`.

## Step 3: Signal Sets and the Event Monitor Core

### Signal Sets

* `kpi/signal.h`: `sigset_t` becomes a `uint32_t`.
* `vcpu_sigwait()` and `sig_wait()` take a set by value and return a set. The numbers stay as they are until step 8.
* Users in the kernel: `IOHIDManager.c`, `gdc_copper.c`, `kdispatch_worker.c`, `sys_clock.c`, `sys_host.c`.
* Users in user space: `dispatch_worker.c`, `Foreground.c`, `user_manager.c`, `status.c`, `signal.c`.
* The dispatchers have to submit the items of *every* signal in the returned set.
* `sig_wait()` returns `EINVAL` for `SIG_FORCE_QUIT` and `SIG_URGENT` already now, and `sig_pending()` leaves them out.

`_reports_collector_loop()` in `IOHIDManager.c` uses 0 as "no signal". This would be `SIGVBL` after the renumbering. The set solves this problem on the way.

### New Files

* `kern/h/kpi/evm.h`: types and constants. No function prototypes.
* `user/lib/libc/h/serena/evm.h`: the functions.
* `kern/src/evm/`: a new kernel package. It needs a `serena_add_package()` line in `kern/CMakeLists.txt`.
  * `EventMonitor.c`, `EventMonitor.h`: the monitor itself.
  * `EventSource.c`, `EventSource.h`: the observer list that is embedded in a source, posting, and the functions that a monitor needs to query a source. This is all that a source needs to know.
* `kern/src/handler/EventMonitorHandler.c`, `.h`: connects a monitor to a descriptor. Needs an entry in `AnyRefs.h`.
* `kern/src/syscall/sys_evm.c`: `evm_create()`, `evm_update()`, `evm_wait()`, `evm_post()`.

### Private Descriptors

* `Handler` gets a flag that says that it is private and a method `shutdown()` that is called when the descriptor of a private handler is closed.
* `HandlerTable_DupHandler()` and `HandlerTable_DupHandlerTo()` fail with `EPERM` for a private handler. This covers dup, passing and sharing. There is always just one descriptor for a monitor.
* Closing the descriptor shuts the monitor down: it is marked as closed and all waiters are woken up. This can't be left to the destruction of the handler, because every blocked `evm_wait()` holds a reference to it. The waiters would wait forever.
* `HandlerTable_SetFlags()` fails with `EPERM` if someone tries to set `O_PERSISTEXEC`.
* A monitor never gets a descriptor below 3. It could otherwise become the stdin of a program that has closed its stdin. `_alloc_fd_slot()` already supports a minimum.

### Registration States

A registration is found through a small hash table in the monitor, protected by the monitor lock. Its flags and the ready list are protected by disabling preemption:

| Flag | Meaning |
|---|---|
| Enabled | The program wants to receive an event |
| Ready | It is on the ready list |
| Claimed | A waiter is checking the state of the source right now |
| Pending | A post has arrived while it was claimed or disabled |
| Removed | It must not be delivered anymore |

Several waiters work on the same monitor, so the following rules are important:

* **Post:** if the registration is enabled and not claimed, put it on the ready list and wake one waiter. Otherwise just set *pending*.
* **Claim:** a waiter takes the registration from the ready list, clears *pending*, sets *claimed* and increments the use count. It then queries the source without holding a monitor lock.
* **The source is ready:** clear *enabled* and *claimed* and deliver the event, unless the registration was removed in the meantime.
* **The source isn't ready:** clear *claimed*. If *pending* is set, put the registration back on the ready list, because the state may have changed after the query.
* **Enable:** set *enabled* and put the registration on the ready list. The next waiter does the check. No separate query is necessary.

Without *claimed*, a second waiter could deliver the same event again. Without *pending*, a state change right after the query would be lost.

### Waiting

1. Disable preemption. Check whether the monitor was closed, then for an abort, then for signals, then for ready registrations and custom events.
2. If there is nothing: wait on the wait queue of the monitor, with `wait_sigs` set to the signals of the caller plus the abort signals. Checking and entering the wait happen without enabling preemption in between.
3. Collect up to `max_events` events as described above. The query may block on the lock of a source. A signal that arrives meanwhile stays pending and is picked up at the end.
4. If nothing was delivered: go back to 1 with the original deadline.
5. **On every way out**, including abort and timeout: if the ready list isn't empty and somebody else is waiting, wake up the next waiter.
6. Copy the results to user space without holding a lock.

Signals are consumed last, right before the return. A call that fails must not have consumed any.

### Custom Events

A ring buffer that is allocated by `evm_create()`. It is protected by disabling preemption and takes one turn in the ready list like a source.

### Tests

This step has no real sources. That is intentional, because it allows us to test waiting and waking alone. `EVM_OP_ADD` fails with `ENOTSUP` for now. The registration states above are therefore implemented but nothing executes them before step 4, which has to test them thoroughly.

* Post and receive: order, payload, `EAGAIN` when the queue is full.
* Timeouts: 0, relative, absolute, none.
* Signals only, events only, both at once. `sigs == 0`, and `EINVAL` for a missing `out_sigs`.
* Four waiters and 10,000 events: every event arrives exactly once and nobody gets stuck.
* Waiters with very short timeouts while events are posted. This is the test for step 5 of the wait.
* Close the monitor while other vcpus wait on it. All of them return with `EBADF`.
* Ctrl-C and `proc_exit()` while vcpus wait.
* Dup, pass, share and `O_PERSISTEXEC` fail. The monitor is gone after an exec.

## Step 4: Descriptor Sources

### 4a: Pipes and Terminals

* `Handler` gets two methods: `getEventSource()` returns the observer list and checks the thresholds, `queryEvents()` checks the current state. A handler can't be registered by default (`EINVAL`). Adding and removing observers is done by the monitor and is the same for all handlers.
* `HandlerTable` gets the list of the monitors of the process. The `reserved` byte of a slot becomes the "is monitored" flag.
* A registration is created while holding the handler table lock, and a close removes the registrations of the slot while holding it. The number could otherwise be reused for a different file in between. The handler is released after dropping the lock, as today.
* The registration holds no reference to the handler. A waiter takes one while it queries the source. It gets it under the monitor lock and only if the registration isn't removed.
* `HandlerTable_DupHandlerTo()`, `HandlerTable_CloseHandlersOnExec()` and `HandlerTable_CloseAll()` have to remove registrations too.
* A monitor is shut down while holding the handler table lock. It could otherwise be gone from the list of monitors while it still has registrations, and nobody would remove those when their descriptor is closed.
* `Pipe.c`: one observer list per end. Posts after a read, a write and a close.
* The threshold is checked **when posting**, not just in the query. Every write would otherwise wake up a waiter and the threshold would save nothing.
* `Terminal.c`: observers for the program end and for the controller end. A hangup is reported to the program end. EOF counts as readable. The program end is writable once 512 bytes are free. The controller end can't ask for writable, because writing input never blocks.
* Thresholds are only supported by pipes. A registration of something else with a threshold fails with `EINVAL`.
* The write end of a pipe reports `FD_EVT_ERROR` once all read ends are closed. The read end reports `FD_EVT_HANGUP` once all write ends are closed.

### 4b: Kernel Timers and HID

* `kern/src/driver/IOTimer.c`, `IOTimer.h`: a sorted list, a mutex, a condition variable and one vcpu, as described in the design.
* The callback is executed without holding the timer lock. A driver may therefore call `IOTimer_Schedule()` while holding the lock that its callback takes.
* `IOHIDManager.c`: observers belong to a reader. Only the active reader is ready. A change of the active reader doesn't have to post, because it drops all pending events and the key repeat.
* A reader is ready if the event queue isn't empty or if the deadline of the key repeat has passed. This check must not change the repeat state.
* The timer is armed in a single place: when a monitor checks the reader, finds nothing and a key is repeating. This covers a consumed event as well as a new registration, because both are followed by a check.
* The timer callback just takes the HID lock, checks that a key is still repeating and posts. It never needs a synchronous cancel.
* Every HID event wakes up the readers with a priority boost now, including those that are blocked in a read. Only events that were posted with `IOHIDManager_PostEvent()` did so before.

The existing users of `kdispatch` timers (`AFDDevice.c`, `FilesystemManager.c`) aren't changed here.

### Tests

* Pipe: readable, writable, hangup, error, all with one and with several waiters.
* Thresholds: not reported below, reported at the limit, reported at a hangup, `EINVAL` above the capacity.
* Level triggering: only a part of the data is read, then enable. The event must come again.
* Another process empties the pipe before the event is delivered. No event is reported.
* Close, dup-to and pass of a registered descriptor. Close in one vcpu while another one waits.
* Close and open again in a loop with several vcpus: no event for the wrong file.
* Terminal: input, EOF, hangup, stopped output (Ctrl-S).
* HID: key repeat through the monitor has the same speed as in a blocking read. No repeats pile up if nobody reads for 5 seconds.
* Performance: one byte ping-pong between two processes with blocking reads and with a monitor, before and after.

Results for 2000 round trips. The monitor needs four system calls per round trip and process instead of two:

| Machine | Blocking read | Monitor |
|---|---|---|
| A4000T | 200 ms | 350 ms |
| A4000 | 450 ms | 750 ms |
| A3000 | 1150 ms | 1883 ms |
| A1200 | 2333 ms | 3834 ms |

Idea for later: a flag for `evm_wait()` that enables the sources again that the calling vcpu has received with its previous call. See [Possible Future Directions](#possible-future-directions).

## Step 5: Child Sources, Process Control and Process Events

### Changes

* **Child sources:** the event source is in the child. Registrations are added while holding the process manager lock. The post happens at the same place as the wakeup of `child_cnd`. Reaping the child removes its registrations from all monitors of the parent.
* **Process control:** system calls `proc_terminate()`, `proc_suspend()` and `proc_resume()`. The libc functions keep their interface.
* **Process events:** `kpi/proc_event.h` with `PROC_EVT_XXX` and the targets, and the system call `proc_sendevent()`. A sent event sets a flag in every registration for it. Disabled preemption protects this, so no extra lock is needed.
* **Reasons:** `PROC_REASON_FORCED` and `PROC_REASON_EVENT`. `signo_causing_termination` is replaced by a reason and an argument.
* Process control and process events use the existing `perm_check_proc_control()`. The kernel sends its events as root.
* `proc_resume()` and `PROC_EVT_RESUME` are reported even if the process wasn't suspended.
* `Terminal_SetScreenSize()` sends `PROC_EVT_WIN_CHANGE` if the size has changed. It has to drop the terminal lock first, like `_signal_foreground_group()` does.

The terminal still sends the old signals for Ctrl-C and friends. Nothing changes for existing programs.

### Tests

* Register a child that is running, is suspended, has already terminated and doesn't exist.
* The event followed by a non-blocking `proc_waitchild()`. Two monitors for the same child: only one of them gets the state, the other one gets `ECHILD` or `EAGAIN`.
* Every process event with and without a registration. The default action must be right in both cases.
* An event that is sent while its source is disabled arrives after the enable.
* Two monitors both receive an event. The default action returns after both registrations are gone.
* `PROC_EVT_RESUME` resumes the process and is reported.
* Permissions: port of the `sig_send_no_perm` test, and a different user.

## Step 6: libdispatch

### Changes

* `dispatch_item_on_fd()`, `dispatch_item_on_proc_event()` and `dispatch_item_on_child()`. New item types that are retired, cancelled and drained like signal items.
* The first call creates the monitor. Workers that are waiting in `sig_wait()` at this time have to be woken up, so that they switch to `evm_wait()`.
* A worker takes one event per wait. More events in one worker would only delay them, while other workers may be idle.
* The source is enabled after the item has finished, unless the item was cancelled.
* **Busy workers:** a worker checks before it executes an item whether another worker is idle. If not, there is a monitor and the concurrency limit permits it, it creates a new worker.
* `_should_relinquish()` must not let the last idle worker go while sources are registered.
* A suspended dispatcher waits for signals only. Events stay in the monitor.
* Cancelling an item removes the registration first. An event that another worker has already received is recognized by looking up the item under the dispatcher lock. The dispatcher must not trust the `context` pointer without this check.
* `dispatch_send_signal()` selects an idle worker, or any worker if none is idle.
* Every registration has a serial number, which is passed to the monitor as the `context`. It identifies events of an old registration, even if the number of a descriptor or the pid was reused.
* An item is retired after it has run if its source is gone, e.g. because it has closed the descriptor or reaped the child.
* A worker that receives signals and an event at the same time wakes up other workers for the additional items.
* A worker checks for pending signals before it relinquishes itself.

### Tests

* Every item type with a serial and a concurrent dispatcher.
* An item never runs twice at the same time.
* All workers but the last possible one are blocked: an event is still handled.
* Cancel while the item is waiting, scheduled and executing. Cancel and free in a loop while events arrive.
* Suspend, resume and terminate with registered sources.
* The existing `dqtest`.

### Known Limitation

A signal that arrives while its item is executing is lost if a different worker of a concurrent dispatcher receives it. This was already the case before this step. Process events, descriptors and child processes don't have this problem.

## Step 7: The Switch

All senders and receivers have to change together, because a signal that nobody listens for terminates the process. This is a single commit.

| File | Change |
|---|---|
| `Terminal.c` | Sends `PROC_EVT_XXX` instead of signals |
| `Foreground.c` | A monitor with interrupt and quit. `Foreground_Sleep()` waits on it |
| `Interpreter.c` | Checks `PROC_REASON_EVENT` |
| `Utilities.c`, `logout.c`, `shutdown.c` | `proc_sendevent()` to the session leader |
| `user_manager.c` | A monitor with the shell, logout and shutdown requests. `SIG_CHILD` is no longer needed |
| `status.c` | A monitor with interrupt and the terminal input |
| `snake/main.c` | `dispatch_item_on_proc_event()` |
| `signal.c`, `raise.c` | A monitor for the signal vcpu, `proc_sendevent()` |
| `term_tests.c`, `signal_tests.c` | Expect `PROC_REASON_EVENT` and the event code |
| `tty.h`, `LineEditor.md` | Descriptions |

Two details need attention:

* **`Foreground.c`** asks whether an interrupt is pending without consuming it. A monitor has no such function. The shell does an `evm_wait()` with a timeout of 0 and remembers the result in `gIsInterrupted`. `discard_interrupt()` has to enable the sources again and then empty the monitor, because an interrupt may have arrived while they were disabled.
* **`user_manager.c`** prefers a shutdown request if several things happen at the same time. It asks for all available events in one call and then decides.

### Tests

By hand on the emulator and on a real machine, because this step touches everything that a user sees:

* Ctrl-C and Ctrl-\ for a running command, at the prompt, in a loop, in `wait` and in a script.
* Ctrl-C in `status`, `snake` and a program with a C `signal()` handler.
* Logout with a prompt, shutdown, `exit`, a shell that crashes.
* `consoled` is killed and restarted while a user is logged in.
* `term_int`, `term_hotkeys` and `signal` tests in ctest.

### Changes to the Plan

* `Foreground_IsInterrupted()` consumes the event and remembers it in `gIsInterrupted`. The sources stay disabled until `discard_interrupt()` is called.
* `status` updates the screen once per second and sleeps in between. It polled its input four times per second before. It still works if its input can't be monitored, e.g. a file.
* `status` and the shell get no process events if the monitor can't be created. `status` exits with an error in this case. The shell works without foreground process groups.
* The kernel still sends `SIG_CHILD`, but nobody listens for it anymore. It is removed in step 8.

## Step 8: Cleanup and Renumbering

* Remove `SIG_CHILD` and `_proc_send_sigchild()`.
* Remove `sig_route()`, `struct sigroute`, all process level targets, the default handling in `Process_Signal.c`, `SIG_TARGET_VCPU_GROUP_ASAM` and `WAIT_REASON_SIGNALED`.
* `kpi/signal.h` and `kern/signal.h` as described in the design. Signals 0 to 23 for everybody, 24 to 31 for the kernel.
* `sig_bit()` without the subtraction. The kernel versions of `SIG_URGENT` and the abort signal get their new numbers.
* Search for all places where 0 or a negative number means "no signal": `dispatch_alloc_signal()`, `kdispatch_alloc_signal()`, `dispatch_free_signal()`.
* Loops from `SIG_MIN` to `SIG_MAX` in both dispatchers and `calloc(SIG_MAX, ...)`: the size of the array is now `SIG_MAX + 1`.
* `vcpu_send_signal()` finds the vcpu faster. `sig_send()` looks up the vcpu without taking the process lock. This needs an id table per process and is done last, with measurements before and after.
* Update `CLAUDE.md` (shell and session leader, kernel packages), the SDK headers and the design document.

### Lost Feature

`sig_send(SIG_TARGET_VCPU, id, SIG_FORCE_QUIT)` forces a single vcpu to relinquish itself today. User space can't do this anymore, because it can't send privileged signals. Only `vcpu_sigkill_test` in ctest uses it.

The recommendation is to drop the feature and the test. Killing a vcpu that may hold a lock is unsafe. The cancel signal is the better answer later.

### Tests

* All of ctest and dqtest.
* `sig_send()` and `sig_wait()` return `EINVAL` for 24 to 31 and for negative numbers. Signal 0 works.
* The speed of `sig_send()` and `sig_wait()` between two vcpus, before and after.

### Changes to the Plan

* The lost feature and `vcpu_sigkill_test` are dropped as recommended.
* The reasons in `kpi/proc_waitchild.h` are renumbered, because `WAIT_REASON_SIGNALED` is gone: exited 1, exception 2, forced 3, event 4.
* `SC_sig_route` is removed from the list of system calls. `cpu_vectors.s` uses the number of `sig_urgent()` directly. A static assert in `syscalls.c` now checks it.
* The id table is a hash table with 8 chains in the process. It is changed while holding the process lock **and** with preemption disabled. One of them is enough to look something up. `sig_send()` disables preemption from the lookup until the signal is delivered, so the vcpu can't go away in between.
* `sig_send()` to a group still takes the process lock and walks the list of vcpus. This is what sending to a vcpu did before. `sig_pingpong` in ctest measures both. The two numbers show what the table saves.
* `sig_send()` no longer drops the signal silently while the process is terminating. It is delivered as usual. This does not affect the termination, because that relies on the abort signal.
* `dispatch_alloc_signal()` hands out the signals from 0 upward. The dispatcher keeps `SIG_MAX` for itself. Items for signals with a higher number run first.

### Results

`sig_pingpong` in ctest, 2000 repetitions. The clock has a resolution of about 17 ms.

| Machine | Round trip, 2 vcpus | Round trip, 13 vcpus | Send to a vcpu, 2 vcpus | Send to a vcpu, 13 vcpus | Send to a group, 1 vcpu |
|---|---|---|---|---|---|
| A4000T | 100 ms | 100 ms | 16 ms | 16 ms | 17 ms |
| A4000 | 200 ms | 217 ms | 34 ms | 16 ms | 34 ms |
| A3000 | 550 ms | 550 ms | 83 ms | 83 ms | 83 ms |
| A1200 | 1166 ms | 1183 ms | 184 ms | 167 ms | 200 ms |

* The cost of a signal doesn't depend on the number of vcpus in the process.
* The lookup without the process lock saves little if nobody else uses the lock and the process has few vcpus: at most about 10% on the A1200, which is close to the resolution of the clock. The benefit is that the sender never has to wait for the lock. This wasn't measured, and there are no numbers from before step 8.
* A round trip takes about half as long as one with a pipe and blocking reads between two processes (see step 4).

## Refinement: One-Shot is Optional

Added after step 8. The previous sections describe the state before this change.

* One-shot mode is off by default and requested per source with `EVM_FLAG_ONESHOT`. This covers the most common use of the `EVM_REARM` idea. See [Possible Future Directions](#possible-future-directions) for the rest.
* `evm_update()` is now called `evm_cntl()`.
* A source that isn't one-shot goes on the `delivered` list of the monitor when its event is delivered. All of them go back to the ready list at the end of `EventMonitor_Wait()`, so that a single call doesn't report a source twice. The next call checks the source again.
* libdispatch only uses one-shot sources if `maxConcurrency` is bigger than 1, and for child processes.
* A serial dispatcher no longer notices that an item has closed its descriptor. The rule is now the same for all dispatchers: cancel the item before you close the descriptor.
* The shell, `status`, `systemd` and the C signal vcpu are single waiters and no longer enable their sources.
* Bug fix: `systemd --user` used all of the CPU while its shell was suspended, because it only picked up the terminated state. The monitor reported the suspended state again and again.
* Tests: `evm_level` and `evm_proc_level` in ctest. `evm_pingpong` measures both modes.

Results of `evm_pingpong` for 2000 round trips:

| Machine | Blocking read | One-shot | Not one-shot |
|---|---|---|---|
| A4000T | 200 ms | 350 ms | 316 ms |
| A4000 | 450 ms | 750 ms | 667 ms |
| A3000 | 1134 ms | 1917 ms | 1667 ms |
| A1200 | 2334 ms | 3866 ms | 3350 ms |

Without one-shot, a round trip is 10 to 13% faster on all machines.

## Possible Future Directions

### `EVM_REENABLE`: Enable One-Shot Sources in `evm_wait()`

**Status:** deferred until there is a program that needs it. It's just a new flag, so adding it later doesn't break anything.

A vcpu that shares a monitor with other vcpus needs an `evm_cntl()` call to enable its one-shot sources again. A flag for `evm_wait()` would save this call: "enable every source again whose event this vcpu has received and that is still disabled".

**Semantics**

* A source belongs to the vcpu that has received its last event. The flag never enables a source that belongs to a different vcpu, e.g. because the source was enabled early with `evm_cntl()` and another vcpu has received the next event.
* The sources are enabled even if the call then times out or only returns signals. The vcpu has said that it is done with them by making the call.
* Sources that were removed or closed in the meantime are ignored.
* A vcpu must not use the flag if it passes events on to other vcpus. The kernel can't detect that they aren't done yet. The flag is therefore opt-in.

**Implementation**

* A registration stores the id of the vcpu that has received its event. This has to be the id and not a pointer, because vcpus are reused. Ids are not reused inside a process.
* The monitor has a list of disabled one-shot sources. It uses `ready_qe`, which is free while a source is disabled.
* `evm_wait()` first walks this list if the flag is set, and moves the sources that belong to the caller to the ready list. The list is protected by disabling preemption, like the ready list. It's short, because it only contains sources whose events are being handled right now.
* `EVM_OP_ENABLE` and the removal of a registration take the source off the list.
* `flags` of `evm_wait()` also contains `TIMER_ABSTIME`. The new flag needs a different bit and has to be masked out before the deadline is calculated.
* This is about 40 to 60 lines in the kernel, without new locks.

**Why It Is Deferred**

libdispatch can't use it:

* The worker that receives an event isn't always the one that executes the item. The kernel would have the wrong owner.
* A worker may execute other items before it waits again. The source would stay disabled during this time, even if other workers are idle.
* The dispatcher needs the result of `EVM_OP_ENABLE` to find out that a child was reaped.

This only leaves programs with their own pool of vcpus, e.g. a server. They would save at most the 10 to 13% that `evm_pingpong` shows, and less if they do real work for every event. They can already receive several events with one `evm_wait()` call and enable all sources with one `evm_cntl()` call.

### `EVM_FLAG_EDGE_TRIGGERED`: Report Changes Instead of States

**Status:** deferred until there is a program that needs it. It's a new flag for an existing field, so adding it later doesn't break anything.

A level-triggered source is reported for as long as it is ready. An edge-triggered source is only reported again after something new has happened, e.g. more data has arrived. The main use is a condition that stays true while the program has nothing to do about it:

* A descriptor that is almost always writable. The program could register it once and leave it registered. With level triggering, it has to add and remove the registration whenever it starts and stops having something to write.
* A hangup or an error, which never goes away. It would be reported just once.

**A Flag per Registration**

The flag belongs in `evm_change_t.flags`, next to `EVM_FLAG_ONESHOT`, and not in `evm_create()`:

* It's a contract with the code that handles this particular source. This code has to read or write until nothing is left. Different sources of one monitor are often handled by different code.
* A program may want to mix the modes, e.g. level-triggered for input and edge-triggered for output.
* libdispatch owns its monitor and shares it between unrelated items. A monitor-wide mode would apply to all of them.
* `evm_create()` has no flags parameter. The registration already has one.

**Semantics**

* A source that is ready when it is added is reported right away.
* After that, it is reported if there was at least one change since the last report **and** it is still ready when `evm_wait()` checks it. Changes are merged: ten writes to a pipe may produce just one event.
* Every change counts, not just the one from "not ready" to "ready". More data in a pipe that wasn't empty is reported too. Programs must not rely on the number of events. An event may also turn out to be superfluous.
* The event contains the current state and not what has changed. If a registration asks for both `FD_EVT_READABLE` and `FD_EVT_WRITABLE`, then a change of one of them also reports the other one if it is true.
* The program has to read or write until it gets `EAGAIN`, so the descriptor needs `O_NONBLOCK`. Whatever is left over isn't reported until the next change. A program that forgets this hangs. This is why the mode must never be the default.
* With a threshold, only changes that reach `min_read` or `min_write` are reported.
* `EVM_OP_ENABLE` requests a new check: the source is reported again if it is still ready. This is useful for a program that stops early to give other sources a turn.
* `EVM_FLAG_EDGE_TRIGGERED` together with `EVM_FLAG_ONESHOT` is `EINVAL`. The enable of a one-shot source checks the current state anyway, so the combination would add nothing.
* It does **not** replace one-shot mode for monitors that are shared between vcpus. If more data arrives while vcpu A is still reading, then vcpu B receives an event for the same pipe.
* Process events already work like this, because they are reported once per send. The flag makes no difference for them. A child is reported once per state change, even if the program doesn't call `proc_waitchild()`. Custom events aren't registered.

Example for a pipe with `O_NONBLOCK`:

```c
if ((evt.events & FD_EVT_READABLE) != 0) {
    while ((n = fd_read(fd, buf, sizeof(buf))) > 0) {
        consume(buf, n);
    }
    // n == -1 and errno == EAGAIN: wait for the next event
    // n == 0: end of file
}
```

**Changes in the Event Monitor**

The sources already tell the monitor about changes, and `delivered` already is the list of sources that were reported by the current `evm_wait()` call. The only question is whether a source goes back to the ready list at the end of the call:

* `kpi/evm.h` and `sys_evm.c`: the new flag and the check for the combination with one-shot.
* `EventSource.h`: a new `EVR_FLAG_EDGE_TRIGGERED`, set by `EventMonitor_AddRegistration()`.
* `_check_claimed_registration()`: an edge-triggered source that is ready goes on the `delivered` list like a level-triggered one. But `EVR_FLAG_PENDING` isn't cleared. It says that a change has arrived during the check.
* `_make_ready_np()`: sets `EVR_FLAG_PENDING` if the source is on the `delivered` list. Today it does nothing in this case.
* `_requeue_delivered_np()`: an edge-triggered source only goes back to the ready list if `EVR_FLAG_PENDING` is set. Otherwise it is just taken off the `delivered` list and the next change makes it ready. This keeps the rule that a single call doesn't return a source twice, and no change is lost.
* `EventMonitor_EnableRegistration()`: calls `EventMonitor_PostRegistration_np()` for an edge-triggered source, even though it is already enabled.

This is about 15 to 20 lines, without new locks or fields. `query()` still runs before every delivery, so a change that somebody else has already dealt with isn't reported.

**Changes in the Sources**

This is the more important part. A level-triggered source is checked again by the next `evm_wait()` call. An edge-triggered source isn't. So there is a new rule for sources: **every** change that may make a source ready has to be posted, and `query()` must not have side effects that the source depends on. State of the existing sources:

| Source | Ready for edge triggering? |
|---|---|
| Pipe | Yes. Every read, write and the last close of an end post. |
| Terminal | Yes. However, the end of every write posts `FD_EVT_WRITABLE`, because it may be the turn of the next writer. A program that monitors this receives an event after each of its own writes. |
| Child process | Yes. Every state change posts. |
| Process events | Yes. No difference. |
| HID manager | **No.** `IOHIDManager_GetAvailableEventCount()` starts the key repeat timer when it is called by `query()` and the queue is empty. This wouldn't happen anymore after the program has read all events, and keys would stop repeating. `IOHIDManager_GetNextEvent()` would have to start the timer when it runs out of events. Until then, the HID manager has to reject the flag. |

New sources, e.g. message ports, should follow the rule from the start.

**libdispatch**

It doesn't need the flag for itself. A serial dispatcher is fine with level triggering and a concurrent one needs one-shot. An edge-triggered item in a concurrent dispatcher would need extra code: a change that arrives while the item is executing has to be remembered, so that the item runs again afterwards. If items should be able to use the mode, then `dispatch_item_on_fd()` needs a flags parameter, and it should only be supported by serial dispatchers at first.

**Tests**

* Data that was only partially read isn't reported again until more data arrives, or until `EVM_OP_ENABLE`.
* A writable pipe and a hangup are reported once.
* A writer that never stops, a reader that reads until `EAGAIN`: no data gets stuck. This test finds lost changes.
* A single call with a big `max_events` doesn't return a source twice, even if data arrives during the call.
* Remove, close and shutdown while a source is on the `delivered` list.
* Key repeat with an edge-triggered HID descriptor.

**Why It Is Deferred**

* It doesn't save system calls for reading. The program needs one `evm_wait()` and at least one `fd_read()` in both modes, and usually a second `fd_read()` to get `EAGAIN`. The kernel only saves the additional check of the source.
* Mistakes are hard to find: a program that doesn't read everything hangs, but only sometimes.
* A program can already add and remove the registration for writing, or use a one-shot source for it and enable it when there is something to write.

### Other Ideas

* `evm_pending()`: lets a busy worker find out whether events or signals are waiting. See section 9 of the design document.
* Remove `kdispatch` from the kernel. Done, see [DiskDriverPlan.md](DiskDriverPlan.md).

## Test Environment

* New ctests go into `evm_tests.c`, `fd_tests.c` and the existing `proc_tests.c`, `sig_tests.c` and `term_tests.c`.
* Every step is tested in the emulator. Steps 3, 4 and 7 are also tested on a real A1200 or A3000, because timing problems show up there first.
* The host tools have to be rebuilt after steps 1, 3, 4, 5 and 8. `diskimage` compiles `Handler.c`, `InodeHandler.c` and `perm_check.c` for the host. New dependencies of these files, e.g. on observer lists, must not break this build. The default implementations in `Handler.c` should therefore not need any code from `kern/src/evm`.

## Main Risks

| Risk | What we do about it |
|---|---|
| Lost wakeup in `evm_wait()` | Step 3 has no real sources. Stress tests with many waiters and short timeouts |
| Deadlock between monitor, handler table and process manager | The lock order above. Every new lock use is checked against it in the review |
| Use of a freed registration, handler or process | Use counts, removal under the handler table lock, termination in one go |
| Ctrl-C, logout or shutdown stop working | The switch is a separate commit that can be reverted |
| ROM is full in the debug build | Size check after every step |
| Memory on small machines | A registration takes well under 100 bytes. Custom event queues are small by default |
