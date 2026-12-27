// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/proc_waitchild.h>
#include <serena/_syscall.h>

int proc_waitchild(int wstate, int match, pid_t id, int flags, proc_childstate_t* _Nonnull res)
{
    return (int)_syscall(SC_proc_waitchild, wstate, match, id, flags, res);
}
