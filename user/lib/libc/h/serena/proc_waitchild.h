// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _SERENA_PROC_WAITCHILD_H
#define _SERENA_PROC_WAITCHILD_H 1

#include <kpi/proc_waitchild.h>

__CPP_BEGIN

// Waits until the specified child, any child or member of a child process group
// changes its state to 'wstate' or any new state. The function remains blocked
// until then if 'flags' does not have PROC_WAIT_NONBLOCKING set. If it has then this
// function returns immediately with the state change information or it fails with
// EAGAIN if no state change has occurred. It fails with ECHILD if the specified
// child does not exist. Returns 0 on success and -1 with errno set on failure.
// This function only takes child processes into account that were spawned with
// proc_spawnattr_setobserved(). All others are treated as if they don't exist.
// Only the most recent state change of a child is available and it is reported
// once. Any vcpu may call this function and more than one vcpu may wait at the
// same time.
// @Concurrency: Safe
extern int proc_waitchild(int wstate, int match, pid_t id, int flags, proc_childstate_t* _Nonnull res);

__CPP_END

#endif /* _SERENA_PROC_WAITCHILD_H */
