//
//  dd_disk.c
//  diskimage
//
//  Created by Dietmar Planitzer on 11/28/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "dd.h"
#include "dd_priv.h"
#include "RamContainer.h"
#include "sefs_init.h"
#include <filesystem/FSUtilities.h>
#include <string.h>


dd_disk_t dd_create_disk(const char* path, const dd_disk_params_t* params, int flags)
{
    dd_disk_t self = calloc(1, sizeof(struct dd_disk));
    if (self == NULL) {
        return NULL;
    }

    const errno_t err = RamContainer_Create(path, params, flags, &self->fsContainer);
    if (err != EOK) {
        free(self);
        errno = err;
        return NULL;
    }

    return self;
}

dd_disk_t dd_open_disk(const char* path, int flags)
{
    dd_disk_t self = calloc(1, sizeof(struct dd_disk));
    if (self == NULL) {
        return NULL;
    }

    const errno_t err = RamContainer_Open(path, &self->fsContainer);
    if (err != EOK) {
        free(self);
        errno = err;
        return NULL;
    }

    if ((flags & DD_MOUNT) == DD_MOUNT) {
        if (dd_mount(self) < 0) {
            dd_close_disk(self, 0);
        }
    }

    return self;
}

int dd_close_disk(dd_disk_t disk, int flags)
{
    decl_try_err();

    if (disk->isFmUp || disk->isFsUp) {
        dd_unmount(disk);
    }

    if (disk) {
        if ((flags & DD_SYNC) == DD_SYNC) {
            err = RamContainer_Sync(disk->fsContainer);
        }
        Object_Release(disk->fsContainer);
        disk->fsContainer = NULL;
    }

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}


void dd_wipe_disk(dd_disk_t disk)
{
    RamContainer_WipeDisk((RamContainerRef)disk);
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
    nanotime_t now;

    if (strcmp(fsType, "sefs")) {
        errno = EINVAL;
        return -1;
    }

    if ((flags & DD_QUICK_FORMAT) == 0) {
        RamContainer_WipeDisk(disk->fsContainer);
    }

    FSGetCurrentTime(&now);
    err = sefs_init((intptr_t)disk->fsContainer, block_write, FSContainer_GetBlockCount(disk->fsContainer), FSContainer_GetBlockSize(disk->fsContainer), &now, rootDirUid, rootDirGid, rootDirPerms, label);
    
    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}
