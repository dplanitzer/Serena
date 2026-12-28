// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/process.h>


int proc_setcwd(const char* _Nonnull path)
{
    return (int)_syscall1(SC_proc_setcwd, path);
}
