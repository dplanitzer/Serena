// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef __DISKIMAGE__

#include "FSOperation.h"
#include "FileHierarchy.h"
#include "FilesystemManager.h"
#include <string.h>
#include <driver/disk/IODiskDriver.h>
#include <filesystem/DiskContainer.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <handler/Handler.h>
#include <kern/devfs.h>
#include <kpi/file.h>
#include <kpi/filesystem.h>
#include <process/ProcessManager.h>
#include <terminal/termfs.h>


static errno_t create_disk_fs(FSOperationRef _Nonnull self, InodeRef _Nonnull _Locked driverNode, unsigned int mode, FilesystemRef _Nullable * _Nonnull pOutFs)
{
    decl_try_err();
    FSContainerRef fsContainer = NULL;
    FilesystemRef fs = NULL;

    // We call open() here to ensure that the node is valid and that the user
    // has the necessary permissions to access it
    try(_FSOperation_OpenFile(self, driverNode, mode));


    // Get the disk driver that is associated with the inode
    IODiskDriverRef disk = dynamiccast(Inode_GetResource(driverNode), IODiskDriver);
    if (disk == NULL) {
        throw(ENODEV);
    }


    // Create a disk container and the filesystem
    try(DiskContainer_Create(disk, mode, &fsContainer));
    try(SerenaFS_Create(fsContainer, (SerenaFSRef*)&fs));

catch:
    Object_Release(fsContainer);

    *pOutFs = fs;
    return err;
}

// Stops and deregisters a registered disk filesystem that could not be mounted.
// The caller still has to release its own reference. Releasing the last
// reference closes the disk session and the disk driver.
static void discard_disk_fs(FilesystemRef _Nonnull fs)
{
    // Nobody else has seen the filesystem yet: it isn't attached to the file
    // hierarchy and the periodic sync only takes out references on modified
    // inodes. So the stop can not fail with EBUSY. It fails with ENXIO if the
    // filesystem was never started, which is fine.
    if (Filesystem_Stop(fs, false) != EBUSY) {
        (void)FilesystemManager_DeregisterFilesystem(gFilesystemManager, fs);
    }
}

// Establishes and starts the filesystem stored on the disk managed by the disk
// driver 'diskPath' and returns the filesystem object in 'pOutFs'. The
// filesystem is registered with the filesystem manager on success and NULL is
// returned on failure.
static errno_t establish_and_start_disk_fs(FSOperationRef _Nonnull self, const char* _Nonnull fsName, const char* _Nonnull diskPath, const char* _Nonnull params, FilesystemRef _Nullable * _Nonnull pOutFs)
{
    decl_try_err();
    const unsigned int mode = O_RDWR;
    FilesystemRef fs = NULL;
    bool isRegistered = false;
    ResolvedPath rp_disk = {NULL};

    // SeFS only for now
    if (strcmp(fsName, FS_MOUNT_SEFS)) {
        throw(EINVAL);
    }

    
    // Resolve the path to the disk device file
    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, diskPath, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &rp_disk));


    // Open the disk driver and establish the filesystem
    Inode_Lock(rp_disk.inode);
    if (Inode_IsDevice(rp_disk.inode)) {
        err = create_disk_fs(self, rp_disk.inode, mode, &fs);
    }
    else {
        err = ENODEV;
    }
    Inode_Unlock(rp_disk.inode);
    throw_iferr(err);


    // Start the filesystem
    try(FilesystemManager_RegisterFilesystem(gFilesystemManager, fs));
    isRegistered = true;
    try(Filesystem_Start(fs, params));

catch:
    ResolvedPath_Deinit(&rp_disk);

    if (err != EOK && fs) {
        if (isRegistered) {
            discard_disk_fs(fs);
        }
        Object_Release(fs);
        fs = NULL;
    }
    *pOutFs = fs;

    return err;
}

static errno_t lookup_catalog(FSOperationRef _Nonnull self, const char* _Nonnull catalogName, FilesystemRef _Nullable * _Nonnull pOutFs)
{
    decl_try_err();
    FilesystemRef fs = NULL;

    if (!strcmp(catalogName, FS_CATALOG_DEV)) {
        fs = devfs_get_fs();
    }
    else if (!strcmp(catalogName, FS_CATALOG_TTY)) {
        fs = termfs_get_fs();
    }
    else {
        *pOutFs = NULL;
        return ENOFS;
    }

    *pOutFs = Object_Retain(fs);
    return EOK;
}

// Mounts the object 'objectName' of type 'type' at the directory 'atDirPath'.
// 'params' are optional mount parameters that are passed to the filesystem to
// mount.
errno_t FSOperation_Mount(FSOperationRef _Nonnull self, const char* _Nonnull objectType, const char* _Nonnull objectName, const char* _Nonnull atDirPath, const char* _Nonnull params)
{
    decl_try_err();
    ResolvedPath rp_atDir;
    FilesystemRef fs = NULL;

    err = FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, atDirPath, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &rp_atDir);
    if (err != EOK) {
        return err;
    }


    // Validate the directory where we want to mount
    if (!Inode_IsDirectory(rp_atDir.inode)) {
        ResolvedPath_Deinit(&rp_atDir);
        return ENOTDIR;
    }
    

    const bool isCatalog = (strcmp(objectType, FS_MOUNT_CATALOG) == 0) ? true : false;

    if (isCatalog) {
        err = lookup_catalog(self, objectName, &fs);
    }
    else {
        err = establish_and_start_disk_fs(self, objectType, objectName, params, &fs);
    }


    // Attach the filesystem. A disk filesystem that we can not attach has to be
    // stopped and deregistered again. Otherwise it would keep the disk open
    // forever.
    if (err == EOK) {
        err = FileHierarchy_AttachFilesystem(self->fileHierarchy, fs, rp_atDir.inode);

        if (err != EOK && !isCatalog) {
            discard_disk_fs(fs);
        }
    }


    ResolvedPath_Deinit(&rp_atDir);
    Object_Release(fs);

    return err;
}

// Unmounts the filesystem mounted at the directory 'atDirPath'.
errno_t FSOperation_Unmount(FSOperationRef _Nonnull self, const char* _Nonnull atDirPath, int flags)
{
    decl_try_err();
    ResolvedPath rp_atDir;
    bool forced = ((flags & FS_UNMOUNT_FORCE) == FS_UNMOUNT_FORCE) ? true : false;

    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, atDirPath, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &rp_atDir));


    // Detach the filesystem. Note that this call consumes rp_atDir.inode, no
    // matter whether it succeeds or fails
    InodeRef atDir = rp_atDir.inode;
    rp_atDir.inode = NULL;
    err = FileHierarchy_DetachFilesystemAt(self->fileHierarchy, atDir, forced);

catch:
    ResolvedPath_Deinit(&rp_atDir);
    return err;
}

errno_t FSOperation_GetPathForNode(FSOperationRef _Nonnull self, InodeRef _Nonnull node, char* _Nonnull buf, size_t bufSize)
{
    return FileHierarchy_GetPath(self->fileHierarchy, node, self->rootDirectory, self->ruid, self->rgid, buf, bufSize);
}

errno_t FSOperation_GetPathForDriver(FSOperationRef _Nonnull self, IODriverRef _Nonnull driver, char* _Nonnull buf, size_t bufSize)
{
    decl_try_err();
    InodeRef ip = NULL;

    try(devfs_acquire_node_for_handle(IODriver_GetDFSHandle(driver), &ip));
    
    err = FSOperation_GetPathForNode(self, ip, buf, bufSize);

catch:
    Inode_Relinquish(ip);

    return err;
}

#endif  /* __DISKIMAGE__ */
