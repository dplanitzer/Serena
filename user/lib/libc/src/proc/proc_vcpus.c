// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/_syscall.h>


int proc_vcpus(vcpuid_t* _Nonnull buf, size_t bufSize)
{
    return (int)_syscall2(SC_proc_vcpus, buf, bufSize);
}
