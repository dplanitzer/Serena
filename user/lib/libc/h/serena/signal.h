// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _SERENA_SIGNAL_H
#define _SERENA_SIGNAL_H 1

#include <_cmndef.h>
#include <_null.h>
#include <ext/nanotime.h>
#include <kpi/signal.h>
#include <serena/types.h>

__CPP_BEGIN

// Updates the process' signal routing table. A new route is added for signal
// 'signo' if 'op' is SIG_ROUTE_ADD. This new route forwards the signal either
// to the vcpu 'id' if 'target' is SIG_TARGET_VCPU or to all members of the vcpu
// group 'id' if 'target' is SIG_TARGET_VCPU_GROUP.
// An existing route for signal 'signo' is deleted if 'op' is SIG_ROUTE_DEL.
// Default signal processing behavior is established once the last active route
// for a signal is deleted.
extern int sig_route(int op, int signo, int target, id_t id);

// Blocks the caller until at least one of the signals in 'set' is delivered to
// the vcpu or the specified timeout has occurred.
// Returns *all* pending signals that are in 'set' in 'out_sigs' and clears them
// from the list of pending signals. The caller owns every signal in 'out_sigs' and
// has to handle all of them. A signal that it ignores is lost.
// Returns 0 on success and -1 with errno set on failure; errno is ETIMEDOUT on a
// timeout and EINVAL if 'set' contains a signal that is reserved for the kernel
// (SIG_FORCE_QUIT and SIG_URGENT). 'out_sigs' is only valid on success.
// The timeout is a duration by default. Pass TIMER_ABSTIME in 'flags' to make
// it an absolute time value. A NULL 'wtp' waits without a timeout.
extern int sig_wait(sigset_t set, int flags, const nanotime_t* _Nullable wtp, sigset_t* _Nonnull out_sigs);

// Returns the set of signals that are pending. This function does not consume
// pending signals and it does not trigger signal handlers. Signals that are reserved
// for the kernel are left out.
extern int sig_pending(sigset_t* _Nonnull set);

// Sends a signal to a process, process group, virtual processor or virtual
// processor group. The 'target' parameter specifies to which target the object
// identified by 'id' belongs. 'signo' is the number of the signal that should
// be sent. If 'target' is SIG_TARGET_PROC and 'id' is 0 then the calling process
// is targeted.
// If 'target' is SIG_TARGET_VCPU and 'id' is 0 then the calling vcpu is targeted.
// If 'target' is SIG_TARGET_PROC_CHILDREN and 'id' is 0 then all children of the
// calling process are targeted. If 'target' is SIG_TARGET_PROC_GROUP and 'id' is
// 0 then all members of the process group are targeted. If 'target' is
// SIG_TARGET_SESSION and 'id' is 0 then the session to which the calling process
// belongs is targeted. 
extern int sig_send(int target, id_t id, int signo);

__CPP_END

#endif /* _SERENA_SIGNAL_H */
