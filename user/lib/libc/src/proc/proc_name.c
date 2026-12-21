// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/_syscall.h>


int proc_name(char* _Nonnull buf, size_t bufSize)
{
    return (int)_syscall(SC_proc_property, PROC_SELF, PROC_PROP_NAME, buf, bufSize);
}
