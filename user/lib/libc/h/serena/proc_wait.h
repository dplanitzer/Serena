//
//  proc_wait.h
//  libc
//
//  Created by Dietmar Planitzer on 5/02/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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
extern int proc_wait(int wstate, int match, pid_t id, int flags, proc_waitres_t* _Nonnull res);

__CPP_END

#endif /* _SERENA_PROC_WAIT_H */
