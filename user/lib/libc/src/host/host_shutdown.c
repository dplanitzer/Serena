// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/host.h>
#include <serena/_syscall.h>


int host_shutdown(int flags)
{
    return (int)_syscall1(SC_host_shutdown, flags);
}
