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
#include <filesystem/FSBlock.h>
#include <filesystem/FSUtilities.h>
#include <filemanager/FileHierarchy.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <filesystem/serenafs/SfsDirectory.h>
#include <filesystem/serenafs/SfsRegularFile.h>
#include <handler/InodeHandler.h>
#include <kern/kernlib.h>
#include <stdbool.h>
#include <string.h>


void dd_init(void)
{
    static bool g_has_inited_classes;

    if (g_has_inited_classes) {
        return;
    }

    _RegisterClass(class(Any));
    _RegisterClass(class(Object));
    _RegisterClass(class(FSContainer));
    _RegisterClass(class(RamContainer));
    _RegisterClass(class(Filesystem));
    _RegisterClass(class(SerenaFS));
    _RegisterClass(class(SfsFile));
    _RegisterClass(class(SfsDirectory));
    _RegisterClass(class(SfsRegularFile));
    _RegisterClass(class(Handler));
    _RegisterClass(class(InodeHandler));
    _RegisterClass(class(FileHierarchy));

    g_has_inited_classes = true;
}

dd_disk_t dd_open_disk(const char* path, int flags, const dd_disk_params_t* params)
{
    dd_disk_t self = calloc(1, sizeof(struct dd_disk));
    if (self == NULL) {
        return NULL;
    }

    const errno_t err = RamContainer_Open(path, flags, params, &self->fsContainer);
    if (err != EOK) {
        free(self);
        errno = err;
        return NULL;
    }

    if ((flags & DDO_MOUNT) == DDO_MOUNT) {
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
        if ((flags & DDC_SYNC) == DDC_SYNC) {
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
    RamContainerRef fsContainer = (RamContainerRef)fd;
    FSBlock blk;
    errno_t e1 = FSContainer_MapBlock(fsContainer, blockAddr, kMapBlock_Replace, &blk);

    if (e1 == EOK) {
        memcpy(blk.data, buf, blockSize);
        e1 = FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_Sync);
    }

    return e1;
}


int dd_format_disk(dd_disk_t disk, const char* fsType, const char* label, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, int flags)
{
    decl_try_err();
    nanotime_t now;

    if (strcmp(fsType, "sefs")) {
        errno = EINVAL;
        return -1;
    }

    if ((flags & DDF_QUICK) == 0) {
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


int dd_map_block(dd_disk_t disk, blkno_t lba, int mode, dd_block_t* blk)
{
    const errno_t err = FSContainer_MapBlock(disk->fsContainer, lba, mode, (FSBlock*)blk);

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}

int dd_unmap_block(dd_disk_t disk, dd_block_t* blk, int mode)
{
    const errno_t err = FSContainer_UnmapBlock(disk->fsContainer, blk->token, mode);

    if (err == EOK) {
        return 0;
    }
    else {
        errno = err;
        return -1;
    }
}

void dd_disk_info(dd_disk_t disk, dd_disk_info_t* info)
{
    RamContainer_GetDiskInfo(disk->fsContainer, info);
}
