// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/evm.h>

int evm_post(int fd, int id, intptr_t arg0, intptr_t arg1)
{
    return (int)_syscall(SC_evm_post, fd, id, arg0, arg1);
}
