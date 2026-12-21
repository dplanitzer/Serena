// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "cmds.h"
#include <serena/filesystem.h>


int cmd_unmount(const char* _Nonnull atPath, bool doForce)
{
    int flags = 0;

    if (doForce) {
        flags |= FS_UNMOUNT_FORCE;
    }

    return fs_unmount(atPath, flags);
}
