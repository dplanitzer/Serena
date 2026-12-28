// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/file.h>
#include <serena/_syscall.h>
#include <__readdir.h>

int fs_attr(dir_t _Nullable wd, const char* _Nonnull path, fs_attr_t* _Nonnull attr)
{
    return (int)_syscall3(SC_fs_attr, (wd) ? _dir_fd(wd) : FD_CWD, path, attr);
}
