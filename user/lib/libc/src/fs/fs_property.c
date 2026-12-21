// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/filesystem.h>
#include <serena/_syscall.h>

int fs_property(fsid_t fsid, int flavor, char* _Nonnull buf, size_t bufSize)
{
    return (int)_syscall(SC_fs_property, fsid, flavor, buf, bufSize);
}
