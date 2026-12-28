// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/_syscall.h>

int proc_terminate(pid_t pid)
{
    return (int)_syscall1(SC_proc_terminate, pid);
}
