//
//  dd_disk.c
//  diskimage
//
//  Created by Dietmar Planitzer on 11/28/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "dd.h"
#include "RamContainer.h"
#include "sefs_init.h"
#include <filesystem/FSUtilities.h>
#include <string.h>


dd_disk_t dd_create_disk(const char* path, const dd_disk_params_t* params, int flags)
{
    RamContainerRef fsContainer;
    const errno_t err = RamContainer_Create(path, params, flags, &fsContainer);

    if (err == EOK) {
        return (dd_disk_t)fsContainer;
    }
    else {
        errno = err;
        return NULL;
    }
}

dd_disk_t dd_open_disk(const char* path)
{
    RamContainerRef fsContainer;
    const errno_t err = RamContainer_Open(path, &fsContainer);

    if (err == EOK) {
        return (dd_disk_t)fsContainer;
    }
    else {
        errno = err;
        return NULL;
    }
}

void dd_wipe_disk(dd_disk_t disk)
{
    RamContainer_WipeDisk((RamContainerRef)disk);
}

int dd_close_disk(dd_disk_t disk, int flags)
{
    decl_try_err();

    if (disk) {
        RamContainerRef fsContainer = disk;
        
        if ((flags & DD_USYNC) == DD_USYNC) {
            err = RamContainer_Sync(fsContainer);
        }
        Object_Release(fsContainer);
    }

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}

static errno_t block_write(intptr_t fd, const void* buf, blkno_t blockAddr, size_t blockSize)
{
    ssize_t bytesWritten;
    const errno_t err = RamContainer_Write((void*)fd, buf, blockSize, blockAddr * blockSize, &bytesWritten);

    return (err == EOK && bytesWritten == blockSize) ? EOK : EIO;
}


int dd_format_disk(dd_disk_t disk, const char* fsType, const char* label, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, int flags)
{
    decl_try_err();
    RamContainerRef fsContainer = disk;
    nanotime_t now;

    if (strcmp(fsType, "sefs")) {
        errno = EINVAL;
        return -1;
    }

    if ((flags & DD_QUICK_FORMAT) == 0) {
        RamContainer_WipeDisk(fsContainer);
    }

    FSGetCurrentTime(&now);
    err = sefs_init((intptr_t)fsContainer, block_write, FSContainer_GetBlockCount(fsContainer), FSContainer_GetBlockSize(fsContainer), &now, rootDirUid, rootDirGid, rootDirPerms, label);
    
    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}
