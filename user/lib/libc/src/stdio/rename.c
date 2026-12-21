// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdio.h>
#include <serena/file.h>


int rename(const char* _Nonnull oldpath, const char* _Nonnull newpath)
{
    return fs_rename(NULL, oldpath, NULL, newpath);
}
