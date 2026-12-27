// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _SERENA_EVM_H
#define _SERENA_EVM_H 1

#include <_cmndef.h>
#include <_null.h>
#include <ext/nanotime.h>
#include <kpi/evm.h>
#include <kpi/fd.h>
#include <kpi/proc_event.h>
#include <kpi/signal.h>
#include <serena/types.h>

__CPP_BEGIN

// An event monitor allows a program to wait for any number of event sources and for
// signals at the same time. Applications should normally use a dispatcher
// (libdispatch) instead of a monitor.
//
// A monitor is named by a descriptor and it is closed with fd_close(). All vcpus
// that are waiting on the monitor at that time return with EBADF. The descriptor is
// private to the process: fd_dup(), fd_dup_to(), sharing it with a new process and
// setting O_PERSISTEXEC fail with EPERM. proc_exec() closes it.
//
// Sources are level-triggered: a source is reported by every evm_wait() call for as long
// as it is ready. E.g. a pipe is reported until all data was read from it. So you don't
// have to read everything at once. On the other hand, you have to do something about
// every event. evm_wait() returns the same event right away otherwise. E.g. remove a
// descriptor that has reported FD_EVT_HANGUP or one that is writable while you have
// nothing to write.
//
// One-shot mode (EVM_FLAG_ONESHOT):
// Turn this mode on if more than one vcpu waits on the same monitor. Leave it off if a
// single vcpu does all the work. This is an example of what may happen without it:
// 1. Data arrives in a pipe. Vcpu A receives the event FD_EVT_READABLE.
// 2. The pipe is still readable because A hasn't called fd_read() yet.
// 3. Vcpu B receives an event for the same pipe.
// 4. A and B read from the pipe at the same time. Each one gets some part of the data,
//    or one of them blocks because the other one has taken everything.
// The kernel doesn't know when A is done. A may have to read more than once to get a
// whole message. A one-shot source is disabled when its event is delivered to A. It
// stays quiet until A enables it again with EVM_OP_ENABLE. The kernel then checks the
// current state of the source. So nothing is lost in between. This costs one more
// evm_cntl() call per event, but a single call is able to enable many sources.
// The mode is selected for every source separately when it is added. Custom events are
// delivered exactly once and don't need it.
//
// Descriptors (EVM_SRC_FD):
// Pipes, terminals and the HID manager can be registered. 'events' is a combination
// of FD_EVT_READABLE and FD_EVT_WRITABLE. FD_EVT_HANGUP and FD_EVT_ERROR are always
// reported. 'data[0]' of an event is the number of bytes that are readable and
// 'data[1]' the number of bytes that are writable. FD_EVT_READABLE with 0 bytes means
// that the next read returns an EOF.
// The registration belongs to the descriptor. It goes away if the descriptor is
// closed, replaced or passed to another process.
// An event is just a hint. Somebody else may already have read the data. So use
// O_NONBLOCK if the program must not block.
//
// A pipe allows you to set a minimum number of bytes that have to be available before
// it is reported as readable or writable. The threshold for reading is ignored after
// a hangup.
//
// Process events (EVM_SRC_PROC):
// 'id' is a PROC_EVT_XXX code. The default action of the event isn't executed anymore
// once at least one monitor has registered it. This is also true while the registration
// is disabled. An event that arrives in the meantime is delivered after the enable. The
// only exception is PROC_EVT_CONTINUE, which always resumes the process.
// There's nothing to read here. So an event is reported once and not until something was
// done about it. It is also reported just once if it was sent again before the delivery.
//
// Child processes (EVM_SRC_CHILD):
// 'id' is the pid of a child that was spawned with proc_spawnattr_setobserved(). The
// event says that the state of the child has changed. Call proc_waitchild() with
// PROC_WAIT_NONBLOCKING to get the new state. The registration goes away once proc_waitchild() has
// returned the terminated state.


// Creates an event monitor and returns its descriptor. The monitor is able to queue
// up to 'post_capacity' custom events. This may be 0 if you don't need custom
// events. Fails with EINVAL if it is bigger than EVM_POST_CAPACITY_MAX. Use
// fd_close() to close/destroy the monitor.
extern int evm_create(size_t post_capacity);

// Controls the event sources of the monitor 'd'. Applies the changes in order. Stops at
// the first one that fails. Returns the number of applied changes, or -1 with errno
// set if the first one failed. Fails with ENOENT if a source that should be removed
// or enabled isn't registered and with EEXIST if a source is already registered.
// Enabling a source that isn't one-shot or that is already enabled has no effect.
// Adding a descriptor fails with EBADF if it isn't open or if its access mode doesn't
// allow the requested events. It fails with EINVAL if it is something that can't be
// registered (e.g. a file or a directory), if it doesn't support the requested events
// or if a threshold is bigger than the capacity of the pipe or isn't supported.
// Adding a child fails with ECHILD if there is no such child or if it isn't observed.
// @Concurrency: Safe
extern int evm_cntl(int fd, const evm_change_t* _Nonnull changes, size_t count);

// Waits until at least one event or one of the signals in 'sigs' is available or
// until the timeout has occurred. Returns events *and* signals if both are
// available.
// Returns the number of events that were stored in 'events'. This number is 0 if
// only signals have arrived. Returns -1 with errno set on failure; errno is
// ETIMEDOUT on a timeout and EBADF if the monitor was closed.
// All pending signals that are in 'sigs' are returned in 'out_sigs' and cleared.
// The caller owns every one of them and has to handle all of them. A signal that it
// ignores is lost. 'out_sigs' is only valid on success. It may be NULL if 'sigs' is
// 0. The call fails with EINVAL otherwise.
// The timeout is a duration by default. Pass TIMER_ABSTIME in 'flags' to make it an
// absolute time value. A NULL 'wtp' waits without a timeout. A duration of 0 polls.
// Any number of vcpus may wait on the same monitor. An event is delivered to exactly
// one of them if its source is one-shot. Otherwise more than one of them may be told
// that the source is ready.
// @Concurrency: Safe
extern int evm_wait(int fd, evm_event_t* _Nonnull events, size_t max_events, sigset_t sigs, sigset_t* _Nullable out_sigs, int flags, const nanotime_t* _Nullable wtp);

// Queues a custom event. It is delivered with the type EVM_SRC_CUSTOM, the id 'id'
// and 'arg0' and 'arg1' as data. Custom events are delivered in the order in which
// they were posted. Never blocks. Fails with EAGAIN if the queue is full.
// Closing the monitor discards queued events. Freeing the memory to which their
// arguments may point is up to you.
// @Concurrency: Safe
extern int evm_post(int fd, int id, intptr_t arg0, intptr_t arg1);

__CPP_END

#endif /* _SERENA_EVM_H */
