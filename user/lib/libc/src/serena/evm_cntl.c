// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/evm.h>

int evm_cntl(int fd, const evm_change_t* _Nonnull changes, size_t count)
{
    return (int)_syscall3(SC_evm_cntl, fd, changes, count);
}
