// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/filesystem.h>
#include <serena/_syscall.h>

int fs_mount(const char* _Nonnull objectType, const char* _Nonnull objectName, const char* _Nonnull atDirPath, const char* _Nonnull params)
{
    return (int)_syscall(SC_fs_mount, objectType, objectName, atDirPath, params);
}
