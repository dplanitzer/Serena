// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/process.h>


_Noreturn void proc_exit(int status)
{
    (void)_syscall1(SC_proc_exit, status);
}
