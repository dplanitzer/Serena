//
//  cmd_mount.c
//  cmd/disk
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "cmds.h"
#include <stddef.h>
#include <serena/disk.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/filesystem.h>


static void sense_disk(const char* _Nonnull diskPath)
{
    const int fd = fs_open(NULL, diskPath, O_RDONLY);

    if (fd >= 0) {
        fd_cntl(fd, IOCMD_DISK_SENSE);
        fd_close(fd);
    }
}

int cmd_mount(const char* _Nonnull diskPath, const char* _Nonnull atPath)
{
    // Best effort: update the drive state in case the disk was changed. The
    // mount below reports any problem with the disk.
    sense_disk(diskPath);

    return fs_mount(FS_MOUNT_SEFS, diskPath, atPath, "");
}
