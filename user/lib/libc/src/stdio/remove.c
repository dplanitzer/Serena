// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdio.h>
#include <serena/file.h>

int remove(const char* _Nonnull path)
{
    return fs_remove(NULL, path);
}
