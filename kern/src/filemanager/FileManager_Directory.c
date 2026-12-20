//
//  FileManager_Directory.c
//  kernel
//
//  Created by Dietmar Planitzer on 12/16/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "FileManager.h"
#include "FileHierarchy.h"
#include <security/perm_check.h>
#include <kpi/fd.h>


// Looks up the directory at 'path' and returns it with an acquired reference
// if the caller has search permission for it.
errno_t FileManager_AcquireDirectoryForPath(FileManagerRef _Nonnull self, const char* _Nonnull path, InodeRef _Nullable * _Nonnull pOutDir)
{
    decl_try_err();
    ResolvedPath r;

    *pOutDir = NULL;

    // Get the inode that represents the new directory
    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r));


    // Make sure that it is actually a directory and that we have at least search
    // permission
    Inode_Lock(r.inode);
    if (Inode_IsDirectory(r.inode)) {
        err = perm_check_node_access(r.inode, self->ruid, self->rgid, X_OK);
    }
    else {
        err = ENOTDIR;
    }
    Inode_Unlock(r.inode);


    if (err == EOK) {
        *pOutDir = r.inode;
        r.inode = NULL;
    }

catch:
    ResolvedPath_Deinit(&r);
    return err;
}

// Returns true if the receiver's working directory is the directory 'dir' or
// inside of it.
bool FileManager_IsWorkingDirectoryInside(FileManagerRef _Nonnull self, InodeRef _Nonnull dir)
{
    return FileHierarchy_IsDescendantOf(self->fileHierarchy, self->workingDirectory, dir);
}

// Returns the current working directory in the form of a path. The path is
// written to the provided buffer 'pBuffer'. The buffer size must be at least as
// large as length(path) + 1.
errno_t FileManager_GetWorkingDirectoryPath(FileManagerRef _Nonnull self, char* _Nonnull pBuffer, size_t bufferSize)
{
    return FileHierarchy_GetPath(self->fileHierarchy, self->workingDirectory, self->rootDirectory, self->ruid, self->rgid, pBuffer, bufferSize);
}


// Creates a new directory. 'permissions' are the file permissions that should be
// assigned to the new directory (modulo the file creation mask).
errno_t FileManager_CreateDirectory(FileManagerRef _Nonnull self, const char* _Nonnull path, fs_perms_t fsperms)
{
    decl_try_err();
    ResolvedPath r;
    DirectoryEntryInsertionHint dih;
    InodeRef ip = NULL;

    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_PredecessorOfTarget, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r));

    const PathComponent* dirName = &r.lastPathComponent;
    const fs_perms_t dirPerms = ~self->umask & (fsperms & 0777);


    // Create the new directory and add it to the parent directory if it doesn't
    // exist; otherwise error out
    Inode_Lock(r.inode);
    // We must have search permission for the parent directory in order to look
    // up the new directory name
    err = perm_check_node_access(r.inode, self->ruid, self->rgid, X_OK);
    if (err == EOK) {
        err = Filesystem_AcquireNodeForName(Inode_GetFilesystem(r.inode), r.inode, dirName, &dih, NULL);
    }
    if (err == ENOENT) {
        // We must have write permissions for the parent directory
        err = perm_check_node_access(r.inode, self->ruid, self->rgid, W_OK);
        if (err == EOK) {
            err = Filesystem_CreateNode(Inode_GetFilesystem(r.inode), r.inode, dirName, &dih, self->ruid, self->rgid, FS_FTYPE_DIR, dirPerms, &ip);
        }
    }
    else if (err == EOK) {
        err = EEXIST;
    }
    Inode_Unlock(r.inode);

catch:
    Inode_Relinquish(ip);
    ResolvedPath_Deinit(&r);
    
    return err;
}

// Opens the directory at the given path and returns an I/O channel that represents
// the open directory.
errno_t FileManager_OpenDirectory(FileManagerRef _Nonnull self, const char* _Nonnull path, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    ResolvedPath r;

    *pOutHandler = NULL;
    
    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r));

    Inode_Lock(r.inode);
    if (Inode_IsDirectory(r.inode)) {
        err = perm_check_node_access(r.inode, self->ruid, self->rgid, R_OK);
    }
    else {
        err = ENOTDIR;
    }
    Inode_Unlock(r.inode);
    throw_iferr(err);
    
    err = Inode_CreateHandler(r.inode, O_RDONLY, pOutHandler);
    
catch:
    ResolvedPath_Deinit(&r);
    return err;
}
