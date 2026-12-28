// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/file.h>
#include <serena/_syscall.h>
#include <__readdir.h>


int fs_create_directory(dir_t _Nullable wd, const char* _Nonnull path, fs_perms_t fsperms)
{
    return (int)_syscall3(SC_fs_create_directory, (wd) ? _dir_fd(wd) : FD_CWD, path, fsperms);
}
