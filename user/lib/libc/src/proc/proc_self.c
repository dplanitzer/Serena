// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/process.h>


pid_t proc_self(void)
{
    return (pid_t)_syscall0(SC_proc_self);
}
