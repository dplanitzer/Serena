// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/file.h>
#include <serena/_syscall.h>
#include <__readdir.h>


int fs_settimes(dir_t _Nullable wd, const char* _Nonnull path, const nanotime_t times[_Nullable 2])
{
    return (int)_syscall3(SC_fs_settimes, (wd) ? _dir_fd(wd) : FD_CWD, path, times);
}
