// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/filesystem.h>
#include <serena/_syscall.h>

int fs_unmount(const char* _Nonnull atDirPath, int flags)
{
    return (int)_syscall2(SC_fs_unmount, atDirPath, flags);
}
