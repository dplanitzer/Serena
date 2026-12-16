//
//  FSManager.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/7/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "dd.h"
#include "dd_priv.h"
#include <stdlib.h>
#include <string.h>
#include <filemanager/FileHierarchy.h>
#include <filesystem/FSUtilities.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <kpi/fs_perms.h>


int dd_mount(dd_disk_t disk)
{
    decl_try_err();
    InodeRef rootDir = NULL;
    FileHierarchyRef fh = NULL;

    try(SerenaFS_Create((FSContainerRef)disk->fsContainer, (SerenaFSRef*)&disk->fs));
    try(Filesystem_Start(disk->fs, ""));
    disk->isFsUp = true;

    try(FileHierarchy_Create(disk->fs, &fh));
    rootDir = FileHierarchy_AcquireRootDirectory(fh);
    FileManager_Init(&disk->fm, fh, UID_ROOT, GID_ROOT, rootDir, rootDir, fs_perms_from_octal(0));
    disk->isFmUp = true;

    Inode_Relinquish(rootDir);
    Object_Release(fh);

    return 0;

catch:
    Object_Release(fh);
    Inode_Relinquish(rootDir);
    dd_unmount(disk);
    errno = err;

    return -1;
}

int dd_unmount(dd_disk_t disk)
{
    errno_t err = EOK;

    if (disk->isFmUp) {
        FileManager_Deinit(&disk->fm);
        disk->isFmUp = false;
    }

    if (disk->fs) {
        if (disk->isFsUp) {
            err = Filesystem_Stop(disk->fs, true);
            disk->isFsUp = false;
        }
        Filesystem_Disconnect(disk->fs);
        Object_Release(disk->fs);
        disk->fs = NULL;
    }

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}
