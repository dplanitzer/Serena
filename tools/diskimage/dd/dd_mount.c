// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "dd.h"
#include "dd_priv.h"
#include <stdlib.h>
#include <string.h>
#include <filemanager/FileHierarchy.h>
#include <filesystem/FSUtilities.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <kpi/filesystem.h>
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
    FSOperation_Init(&disk->fsop, fh, UID_ROOT, GID_ROOT, rootDir, rootDir, fs_perms_from_octal(0));
    disk->isFsopUp = true;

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

    if (disk->isFsopUp) {
        FSOperation_Deinit(&disk->fsop);
        disk->isFsopUp = false;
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

int dd_fs_info(dd_disk_t disk, dd_fs_info_t* info)
{
    fs_basic_info_t fsi;

    if (disk->fs == NULL) {
        errno = ENODEV;
        return -1;
    }

    const errno_t err = Filesystem_GetInfo(disk->fs, FS_INFO_BASIC, &fsi);
    if (err != EOK) {
        errno = err;
        return -1;
    }

    info->blockSize = fsi.blockSize;
    info->blockCount = fsi.capacity;
    info->usedBlockCount = fsi.count;
    info->isReadOnly = ((fsi.flags & FS_FLAG_READ_ONLY) == FS_FLAG_READ_ONLY || RamContainer_IsReadOnly(disk->fsContainer)) ? true : false;
    memcpy(info->type, fsi.type, sizeof(info->type));

    return 0;
}

int dd_label(dd_disk_t disk, char* buf, size_t bufSize)
{
    if (disk->fs == NULL) {
        errno = ENODEV;
        return -1;
    }

    const errno_t err = Filesystem_GetProperty(disk->fs, FS_PROP_LABEL, buf, bufSize);
    if (err != EOK) {
        errno = err;
        return -1;
    }

    return 0;
}
