// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/proc_wait.h>
#include <serena/_syscall.h>

int proc_wait(int wstate, int match, pid_t id, int flags, proc_waitres_t* _Nonnull res)
{
    return (int)_syscall(SC_proc_wait, wstate, match, id, flags, res);
}
