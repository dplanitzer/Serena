// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/host.h>
#include <serena/_syscall.h>


int cpu_info(cpuid_t cpuid, int flavor, cpu_info_ref _Nonnull info)
{
    return (int)_syscall3(SC_cpu_info, cpuid, flavor, info);
}
