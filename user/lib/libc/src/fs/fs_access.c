// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/file.h>
#include <__readdir.h>


int fs_access(dir_t _Nullable wd, const char* _Nonnull path, int mode)
{
    return (int)_syscall3(SC_fs_access, (wd) ? _dir_fd(wd) : FD_CWD, path, mode);
}
