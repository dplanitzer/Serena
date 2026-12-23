// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _SERENA_PROC_WAIT_H
#define _SERENA_PROC_WAIT_H 1

#include <kpi/proc_wait.h>

__CPP_BEGIN

// Waits until the specified child, any child or member of a child process group
// changes its state to 'wstate' or any new state. The function remains blocked
// until then if 'flags' does not have WAIT_NONBLOCKING set. If it has then this
// function returns immediately with the state change information or it fails with
// EAGAIN if no state change has occurred. It fails with ECHILD if the specified
// child does not exist. Returns 0 on success and -1 with errno set on failure.
// NOTE: a blocking wait is woken up by SIG_CHILD, which is ignored by default.
// Use sig_route() to route SIG_CHILD to the calling vcpu before you spawn the
// child. Otherwise this function may block forever.
extern int proc_wait(int wstate, int match, pid_t id, int flags, proc_waitres_t* _Nonnull res);

__CPP_END

#endif /* _SERENA_PROC_WAIT_H */
