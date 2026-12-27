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

// Blocks the caller until at least one of the signals in 'set' is delivered to
// the vcpu or the specified timeout has occurred.
// Returns *all* pending signals that are in 'set' in 'out_sigs' and clears them
// from the list of pending signals. The caller owns every signal in 'out_sigs' and
// has to handle all of them. A signal that it ignores is lost.
// Returns 0 on success and -1 with errno set on failure; errno is ETIMEDOUT on a
// timeout and EINVAL if 'set' contains a signal that is reserved for the kernel
// (every signal above SIG_MAX). 'out_sigs' is only valid on success.
// The timeout is a duration by default. Pass TIMER_ABSTIME in 'flags' to make
// it an absolute time value. A NULL 'wtp' waits without a timeout.
extern int sig_wait(sigset_t set, int flags, const nanotime_t* _Nullable wtp, sigset_t* _Nonnull out_sigs);

// Returns the set of signals that are pending. This function does not consume
// pending signals and it does not trigger signal handlers. Signals that are reserved
// for the kernel are left out.
extern int sig_pending(sigset_t* _Nonnull set);

// Sends the signal 'signo' to a vcpu or a vcpu group in the calling process. The
// 'target' parameter specifies what 'id' identifies:
// SIG_TARGET_VCPU: the vcpu with the id 'id'. VCPUID_SELF is the calling vcpu
// SIG_TARGET_VCPU_GROUP: every vcpu that is a member of the vcpu group 'id'
// 'signo' is a number in the range SIG_MIN to SIG_MAX. The signal stays pending until
// the vcpu picks it up with sig_wait() or evm_wait(). Sending a signal that is already
// pending has no effect.
// Returns 0 on success and -1 with errno set on failure; errno is EINVAL if 'target' or
// 'signo' is invalid and ENOVCPU if there is no such vcpu or the group has no members.
// Use proc_sendevent() to notify another process.
extern int sig_send(int target, id_t id, int signo);

__CPP_END

#endif /* _SERENA_SIGNAL_H */
