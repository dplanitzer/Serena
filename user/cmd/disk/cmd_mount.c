// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "cmds.h"
#include <stddef.h>
#include <serena/filesystem.h>


int cmd_mount(const char* _Nonnull diskPath, const char* _Nonnull atPath)
{
    return fs_mount(FS_MOUNT_SEFS, diskPath, atPath, "");
}
