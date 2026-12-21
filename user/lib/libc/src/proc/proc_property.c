// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/_syscall.h>


int proc_property(pid_t pid, int flavor, char* _Nonnull buf, size_t bufSize)
{
    return (int)_syscall(SC_proc_property, pid, flavor, buf, bufSize);
}
