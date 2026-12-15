//
//  cmd_unmount.c
//  cmd/disk
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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
