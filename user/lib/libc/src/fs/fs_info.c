// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/filesystem.h>
#include <serena/_syscall.h>


int fs_info(fsid_t fsid, int flavor, fs_info_ref _Nonnull info)
{
    return (int)_syscall3(SC_fs_info, fsid, flavor, info);
}
