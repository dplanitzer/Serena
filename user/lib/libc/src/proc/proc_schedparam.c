// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/_syscall.h>


int proc_schedparam(pid_t pid, int type, int* _Nonnull param)
{
    return (int)_syscall3(SC_proc_schedparam, pid, type, param);
}

int proc_setschedparam(pid_t pid, int type, const int* _Nonnull param)
{
    return (int)_syscall3(SC_proc_setschedparam, pid, type, param);
}
