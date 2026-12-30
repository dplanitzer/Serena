// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/filesystem.h>


int fs_sync(void)
{
    return (int)_syscall0(SC_fs_sync);
}
