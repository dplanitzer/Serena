// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "DiskContainer.h"
#include <driver/disk/IODiskDriver.h>
#include <filesystem/Filesystem.h>
#include <kpi/file.h>
#include <process/Process.h>

final_class_ivars(DiskContainer, FSContainer,
    IODiskDriverRef _Nonnull driver;
    DiskCacheRef _Nonnull    diskCache;
    DiskSessionRef _Nonnull  session;
);


errno_t DiskContainer_Create(IODiskDriverRef _Nonnull disk, fd_flags_t oflags, FSContainerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    struct DiskContainer* self = NULL;
    disk_info_t info;
    DiskSessionRef session = NULL;
    uint32_t flags = 0;

    err = IODriver_Open(disk, oflags);
    if (err != EOK) {
        *pOutSelf = NULL;
        return err;
    }

    try(IODiskDriver_GetDiskInfo(disk, &info));

    if ((info.flags & DISK_FLAG_READ_ONLY) == DISK_FLAG_READ_ONLY) {
        flags |= FS_FLAG_READ_ONLY;
    }
    if ((info.flags & DISK_FLAG_REMOVABLE) == DISK_FLAG_REMOVABLE) {
        flags |= FS_FLAG_REMOVABLE;
    }

    try(DiskCache_OpenSession(gDiskCache, disk, &info, &session));
    try(FSContainer_Create(class(DiskContainer), DiskCache_GetBlockCount(gDiskCache, session), DiskCache_GetBlockSize(gDiskCache), flags, (FSContainerRef*)&self));
    self->driver = Object_Retain(disk);
    self->diskCache = gDiskCache;
    self->session = session;

catch:
    if (err != EOK) {
        DiskCache_DestroySession(gDiskCache, session);
        IODriver_Close(disk);
    }
    *pOutSelf = (FSContainerRef)self;
    
    return err;
}

void DiskContainer_deinit(DiskContainerRef _Nonnull self)
{
    if (self->diskCache) {
        DiskCache_DestroySession(self->diskCache, self->session);
        self->session = NULL;
        self->diskCache = NULL;
    }

    if (self->driver) {
        IODriver_Close(self->driver);
        Object_Release(self->driver);
        self->driver = NULL;
    }
}

// The disk may turn out to be write-protected after we've been created. Make sure
// that the filesystem learns about it: Filesystem_IsReadOnly() checks our flags
static errno_t DiskContainer_CheckError(DiskContainerRef _Nonnull self, errno_t err)
{
    if (err == EROFS) {
        self->super.flags |= FS_FLAG_READ_ONLY;
    }

    return err;
}

errno_t DiskContainer_disconnect(DiskContainerRef _Nonnull self)
{
    // Closing the session waits for outstanding mappings and then writes all
    // dirty blocks of the session to disk
    return DiskCache_CloseSession(self->diskCache, self->session);
}

errno_t DiskContainer_mapBlock(DiskContainerRef _Nonnull self, blkno_t lba, MapBlock mode, FSBlock* _Nonnull blk)
{
    return DiskContainer_CheckError(self, DiskCache_MapBlock(self->diskCache, self->session, lba, mode, blk));
}

errno_t DiskContainer_unmapBlock(DiskContainerRef _Nonnull self, intptr_t token, WriteBlock mode)
{
    return DiskContainer_CheckError(self, DiskCache_UnmapBlock(self->diskCache, self->session, token, mode));
}

errno_t DiskContainer_prefetchBlock(DiskContainerRef _Nonnull self, blkno_t lba)
{
    return DiskCache_PrefetchBlock(self->diskCache, self->session, lba);
}


errno_t DiskContainer_syncBlock(DiskContainerRef _Nonnull self, blkno_t lba)
{
    return DiskContainer_CheckError(self, DiskCache_SyncBlock(self->diskCache, self->session, lba));
}

errno_t DiskContainer_sync(DiskContainerRef _Nonnull self)
{
    return DiskContainer_CheckError(self, DiskCache_Sync(self->diskCache, self->session));
}


errno_t DiskContainer_getInfo(DiskContainerRef _Nonnull self, int flavor, fs_info_ref _Nonnull pOutInfo)
{
    switch (flavor) {
        case FS_INFO_DISK:
            return IODiskDriver_GetDiskInfo(self->driver, pOutInfo);

        default:
            return EINVAL;
    }
}

errno_t DiskContainer_getProperty(DiskContainerRef _Nonnull self, int flavor, char* _Nonnull buf, size_t bufSize)
{
    switch (flavor) {
        case FS_PROP_DISKPATH:
            return Process_GetPathForDriver(Process_GetCurrent(), (IODriverRef)self->driver, buf, bufSize);
            break;

        default:
            return EINVAL;
    }
}


class_func_defs(DiskContainer, FSContainer,
override_func_def(deinit, DiskContainer, Object)
override_func_def(disconnect, DiskContainer, FSContainer)
override_func_def(mapBlock, DiskContainer, FSContainer)
override_func_def(unmapBlock, DiskContainer, FSContainer)
override_func_def(prefetchBlock, DiskContainer, FSContainer)
override_func_def(syncBlock, DiskContainer, FSContainer)
override_func_def(sync, DiskContainer, FSContainer)
override_func_def(getInfo, DiskContainer, FSContainer)
override_func_def(getProperty, DiskContainer, FSContainer)
);
