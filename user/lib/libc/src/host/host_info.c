// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/host.h>
#include <serena/_syscall.h>


int host_info(int flavor, host_info_ref _Nonnull info)
{
    return (int)_syscall2(SC_host_info, flavor, info);
}
