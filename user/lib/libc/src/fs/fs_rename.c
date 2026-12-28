// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <serena/file.h>
#include <serena/_syscall.h>
#include <__readdir.h>


int fs_rename(dir_t _Nullable wd, const char* _Nonnull oldpath, const char* _Nonnull newpath)
{
    return (int)_syscall3(SC_fs_rename, (wd) ? _dir_fd(wd) : FD_CWD, oldpath, newpath);
}
