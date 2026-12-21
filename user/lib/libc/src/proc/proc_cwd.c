// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/process.h>


int proc_cwd(char* _Nonnull buffer, size_t bufferSize)
{
    return (int)_syscall(SC_proc_property, PROC_SELF, PROC_PROP_CWD, buffer, bufferSize);
}
