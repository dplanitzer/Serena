// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/_syscall.h>


int proc_info(pid_t pid, int flavor, proc_info_ref _Nonnull info)
{
    return (int)_syscall3(SC_proc_info, pid, flavor, info);
}
