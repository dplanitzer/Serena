// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/_syscall.h>

void proc_setumask(fs_perms_t umask)
{
    (void)_syscall1(SC_proc_setumask, umask);
}
