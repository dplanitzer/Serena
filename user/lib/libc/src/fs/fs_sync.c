// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/process.h>


void fs_sync(void)
{
    (void)_syscall(SC_fs_sync);
}
