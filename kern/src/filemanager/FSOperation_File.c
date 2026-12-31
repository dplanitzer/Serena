// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "FSOperation.h"
#include "FileHierarchy.h"
#include <security/perm_check.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <kpi/uid.h>


errno_t _FSOperation_OpenFile(FSOperationRef _Nonnull self, InodeRef _Nonnull _Locked pFile, fd_flags_t oflags)
{
    decl_try_err();
    FilesystemRef fs = Inode_GetFilesystem(pFile);
    int accessMode = 0;


    // This must be some kind of file and not a directory
    if (Inode_IsDirectory(pFile)) {
        return EISDIR;
    }


    // Opening a driver for information doesn't give access to its data. So this
    // requires no permissions, just like getting the attributes of a file
    if ((oflags & O_INFONLY) == O_INFONLY) {
        if ((oflags & (O_RDWR | O_TRUNC)) != 0 || Inode_GetFileType(pFile) != FS_FTYPE_DEV) {
            return EINVAL;
        }
        return EOK;
    }


    // Calculate the desired access mode
    if ((oflags & O_RDWR) == 0) {
        return EACCESS;
    }
    if ((oflags & O_RDONLY) == O_RDONLY) {
        accessMode |= R_OK;
    }
    if ((oflags & O_WRONLY) == O_WRONLY || (oflags & O_TRUNC) == O_TRUNC) {
        accessMode |= W_OK;
    }
    if ((oflags & O_EXONLY) == O_EXONLY) {
        accessMode |= X_OK;
    }


    // Check access mode, validate the file size and truncate the file if
    // requested
    err = perm_check_node_access(pFile, self->ruid, self->rgid, accessMode);
    if (err == EOK) {
        const off_t siz = Inode_GetFileSize(pFile);

        if (siz > 0ll && ((oflags & O_TRUNC) == O_TRUNC)) {
            err = Inode_Truncate(pFile, 0);
        }
        else if (siz < 0ll) {
            // A negative file size is treated as an overflow
            err = EOVERFLOW;
        }
    }
    
    return err;
}

// Creates a file in the given filesystem location.
errno_t FSOperation_CreateFile(FSOperationRef _Nonnull self, const char* _Nonnull path, fd_flags_t oflags, fs_perms_t fsperms, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    ResolvedPath r;
    DirectoryEntryInsertionHint dih;
    InodeRef dir = NULL;
    InodeRef ip = NULL;

    *pOutHandler = NULL;

    // A driver can't be created
    if ((oflags & O_INFONLY) == O_INFONLY) {
        return EINVAL;
    }

    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_PredecessorOfTarget, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r));

    const PathComponent* name = &r.lastPathComponent;
    FilesystemRef pFS = Inode_GetFilesystem(r.inode);
    dir = r.inode;
    r.inode = NULL;
    Inode_Lock(dir);


    // Can not create a file with names . or ..
    if ((name->count == 1 && name->name[0] == '.')
        || (name->count == 2 && name->name[0] == '.' && name->name[1] == '.')) {
        throw(EISDIR);
    }


    // We must have search permission for the parent directory in order to
    // look up the last path component
    try(perm_check_node_access(dir, self->ruid, self->rgid, X_OK));


    // The last path component must not exist
    err = Filesystem_AcquireNodeForName(pFS, dir, name, &dih, &ip);


    // A path with a trailing slash names a directory. We can neither open nor
    // create a directory here
    if (r.mustBeDirectory) {
        if (err == EOK && !Inode_IsDirectory(ip)) {
            throw(ENOTDIR);
        }
        if (err == EOK || err == ENOENT) {
            throw(EISDIR);
        }
        throw(err);
    }


    if (err == EOK) {
        // File exists - reject the operation in exclusive mode and open the
        // file otherwise
        if ((oflags & O_EXCL) == O_EXCL) {
            // Exclusive mode: File already exists -> throw an error
            throw(EEXIST);
        }
        else {
            Inode_Lock(ip);
            err = _FSOperation_OpenFile(self, ip, oflags);
            Inode_Unlock(ip);
            throw_iferr(err);
        }
    }
    else if (err == ENOENT) {
        // File does not exist - create it
        const fs_perms_t filePerms = ~self->umask & (fsperms & 0777);


        // At least one of read and write access must be requested. Note that
        // the permissions of the new file do not restrict the access mode of
        // this open: the file is opened with the requested access mode even if
        // 'fsperms' does not grant it (POSIX). The permissions only apply to
        // later opens.
        if ((oflags & O_RDWR) == 0) {
            throw(EACCESS);
        }


        // We must have write permissions for the parent directory
        try(perm_check_node_access(dir, self->ruid, self->rgid, W_OK));


        // Create the new file and add it to its parent directory
        try(Filesystem_CreateNode(pFS, dir, name, &dih, self->ruid, self->rgid, FS_FTYPE_REG, filePerms, &ip));
    }
    else {
        throw(err);
    }


    // Create the inode specific handler
    err = Inode_CreateHandler(ip, oflags, pOutHandler);

catch:
    Inode_Relinquish(ip);
    Inode_UnlockRelinquish(dir);

    ResolvedPath_Deinit(&r);
    
    return err;
}

// Opens the given file or named resource. Opening directories is handled by the
// FSOperation_OpenDirectory() function.
errno_t FSOperation_OpenFile(FSOperationRef _Nonnull self, const char* _Nonnull path, fd_flags_t oflags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    ResolvedPath r;

    *pOutHandler = NULL;

    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r));

    Inode_Lock(r.inode);
    err = _FSOperation_OpenFile(self, r.inode, oflags);
    Inode_Unlock(r.inode);
    throw_iferr(err);

    err = Inode_CreateHandler(r.inode, oflags, pOutHandler);

catch:
    ResolvedPath_Deinit(&r);
    return err;
}

errno_t FSOperation_GetAttributes(FSOperationRef _Nonnull self, const char* _Nonnull path, fs_attr_t* _Nonnull pOutInfo)
{
    decl_try_err();
    ResolvedPath r;

    if ((err = FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r)) == EOK) {
        Inode_Lock(r.inode);
        Inode_GetAttributes(r.inode, pOutInfo);
        Inode_Unlock(r.inode);
    }

    ResolvedPath_Deinit(&r);
    return err;
}

errno_t FSOperation_SetFilePermissions(FSOperationRef _Nonnull self, const char* _Nonnull path, fs_perms_t fsperms)
{
    decl_try_err();
    ResolvedPath r;

    if ((err = FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r)) == EOK) {
        // Only the owner of a file may change its metadata.
        
        Inode_Lock(r.inode);
        err = perm_check_node_attr_update(r.inode, self->ruid);
        if (err == EOK) {
            Inode_SetPermissions(r.inode, fsperms);
        }
        Inode_Unlock(r.inode);
    }

    ResolvedPath_Deinit(&r);
    
    return err;
}

// Modifies information about the file at the given path.
errno_t FSOperation_SetFileOwner(FSOperationRef _Nonnull self, const char* _Nonnull path, uid_t uid, gid_t gid)
{
    decl_try_err();
    ResolvedPath r;

    if ((err = FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r)) == EOK) {
        // Only the owner of a file may change its metadata. Additionally (POSIX
        // restricted chown):
        // - only root may change the owner of a file
        // - the owner may change the group of a file only to its own group
        // A uid or gid of -1 leaves the respective id unchanged.
        Inode_Lock(r.inode);
        err = perm_check_node_attr_update(r.inode, self->ruid);
        if (err == EOK && self->ruid != UID_ROOT) {
            if (uid != (uid_t)-1 && uid != Inode_GetUserId(r.inode)) {
                err = EPERM;
            }
            else if (gid != (gid_t)-1 && gid != Inode_GetGroupId(r.inode) && gid != self->rgid) {
                err = EPERM;
            }
        }
        if (err == EOK) {
            Inode_SetOwner(r.inode, uid, gid);
        }
        Inode_Unlock(r.inode);
    }

    ResolvedPath_Deinit(&r);
    
    return err;
}

errno_t FSOperation_SetFileTimestamps(FSOperationRef _Nonnull self, const char* _Nonnull path, const nanotime_t times[_Nullable 2])
{
    decl_try_err();
    ResolvedPath r;

    if ((err = FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r)) == EOK) {
        // Only the owner of a file may set its timestamps to arbitrary values.
        // Anyone with write permission may set them to the current time.
        const int isTotalOmit = (times && times[0].tv_nsec == FS_TIME_OMIT && times[1].tv_nsec == FS_TIME_OMIT);
        const int isNowOnly = (times == NULL)
            || ((times[0].tv_nsec == FS_TIME_NOW || times[0].tv_nsec == FS_TIME_OMIT)
                && (times[1].tv_nsec == FS_TIME_NOW || times[1].tv_nsec == FS_TIME_OMIT));
        
        if (!isTotalOmit) {
            Inode_Lock(r.inode);
            err = perm_check_node_attr_update(r.inode, self->ruid);
            if (err == EPERM && isNowOnly) {
                err = perm_check_node_access(r.inode, self->ruid, self->rgid, W_OK);
            }
            if (err == EOK) {
                Inode_SetTimes(r.inode, times);
            }
            Inode_Unlock(r.inode);
        }
    }

    ResolvedPath_Deinit(&r);
    
    return err;
}

// Sets the length of an existing file. The file may either be reduced in size
// or expanded.
errno_t FSOperation_TruncateFile(FSOperationRef _Nonnull self, const char* _Nonnull path, off_t length)
{
    decl_try_err();
    ResolvedPath r;

    if (length < 0ll) {
        return EINVAL;
    }
    
    if ((err = FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r)) == EOK) {
        Inode_Lock(r.inode);
        if (Inode_IsRegularFile(r.inode)) {
            err = perm_check_node_access(r.inode, self->ruid, self->rgid, W_OK);
            if (err == EOK) {
                err = Inode_Truncate(r.inode, length);
            }
        }
        else if (Inode_IsDirectory(r.inode)) {
            err = EISDIR;
        }
        else {
            err = EINVAL;
        }
        Inode_Unlock(r.inode);
    }

    ResolvedPath_Deinit(&r);

    return err;
}

// Returns EOK if the given file is accessible assuming the given access mode;
// returns a suitable error otherwise. If the mode is 0, then a check whether the
// file exists at all is executed.
errno_t FSOperation_CheckAccess(FSOperationRef _Nonnull self, const char* _Nonnull path, int mode)
{
    decl_try_err();
    ResolvedPath r;

    if ((mode & ~(R_OK | W_OK | X_OK)) != 0) {
        return EINVAL;
    }

    if ((err = FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_Target, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r)) == EOK) {
        if (mode != F_OK) {
            Inode_Lock(r.inode);
            err = perm_check_node_access(r.inode, self->ruid, self->rgid, mode);
            Inode_Unlock(r.inode);
        }
    }

    ResolvedPath_Deinit(&r);

    return err;
}

// Unlinks the inode at the path 'path'.
errno_t FSOperation_Unlink(FSOperationRef _Nonnull self, const char* _Nonnull path, int mode)
{
    decl_try_err();
    ResolvedPath r;
    InodeRef dir = NULL;
    InodeRef target = NULL;

    // Get the parent of 'target'
    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_PredecessorOfTarget, path, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &r));

    const PathComponent* name = &r.lastPathComponent;
    dir = r.inode;
    r.inode = NULL;
    Inode_Lock(dir);


    // A path that ends in . or .. is not legal
    if ((name->count == 1 && name->name[0] == '.')
        || (name->count == 2 && name->name[0] == '.' && name->name[1] == '.')) {
        throw(EINVAL);
    }


    // Figure out what the target node is. We must have search permission for
    // the parent directory in order to look it up
    try(perm_check_node_access(dir, self->ruid, self->rgid, X_OK));
    try(Filesystem_AcquireNodeForName(Inode_GetFilesystem(dir), dir, name, NULL, &target));
    Inode_Lock(target);


    // A path with a trailing slash must name a directory
    if (r.mustBeDirectory && !Inode_IsDirectory(target)) {
        throw(ENOTDIR);
    }


    switch (mode) {
        case __FS_ULNK_ANY:
            break;

        case __FS_ULNK_FIL_ONLY:
            if (Inode_IsDirectory(target)) {
                throw(EISDIR);
            }
            break;

        case __FS_ULNK_DIR_ONLY:
            if (!Inode_IsDirectory(target)) {
                throw(ENOTDIR);
            }
            break;

        default:
            throw(EINVAL);
            break;
    }


    if (Inode_IsDirectory(target)) {
        // Can not unlink a mountpoint
        if (FileHierarchy_IsAttachmentPoint(self->fileHierarchy, target)) {
            throw(EBUSY);
        }


        // Can not unlink the root of a filesystem
        if (Inode_GetId(target) == Inode_GetId(dir)) {
            throw(EBUSY);
        }


        // Can not unlink the process' root directory
        if (Inode_Equals(self->rootDirectory, target)) {
            throw(EBUSY);
        }
    }


    // We must have write permissions for 'dir'
    err = perm_check_node_access(dir, self->ruid, self->rgid, W_OK);
    if (err == EOK) {
        err = Filesystem_Unlink(Inode_GetFilesystem(target), target, dir);
    }

catch:
    Inode_UnlockRelinquish(target);
    Inode_UnlockRelinquish(dir);

    ResolvedPath_Deinit(&r);

    return err;
}

static void ilock_ordered(InodeRef _Nonnull ip, InodeRef _Nonnull ipp[4], int* _Nonnull pCount)
{
    for(int i = 0; i < *pCount; i++) {
        if (Inode_Equals(ip, ipp[i])) {
            return;
        }
    }

    Inode_Lock(ip);
    ipp[*pCount] = ip;
    *pCount = *pCount + 1;
}

static void iunlock_ordered_all(InodeRef _Nonnull ipp[4], int* _Nonnull pCount)
{
    for (int i = *pCount - 1; i >= 0; i--) {
        Inode_Unlock(ipp[i]);
        ipp[i] = NULL;
    }
    *pCount = 0;
}

// Returns true if 'dir' is the directory 'node' or an ancestor of 'node'. Both
// must belong to the same filesystem. The caller must hold the rename lock: the
// parent of a node can only change while the rename lock is held. So it is safe
// to follow the parent links without holding the inode locks.
static bool is_same_or_ancestor_of(InodeRef _Nonnull dir, InodeRef _Nonnull node)
{
    InodeRef pCurDir = Inode_Reacquire(node);
    bool r = false;

    for (;;) {
        InodeRef pParentDir = NULL;

        if (Inode_Equals(pCurDir, dir)) {
            r = true;
            break;
        }

        if (Filesystem_AcquireParentNode(Inode_GetFilesystem(pCurDir), pCurDir, &pParentDir) != EOK) {
            break;
        }
        if (Inode_Equals(pParentDir, pCurDir)) {
            // Reached the root directory of the filesystem
            Inode_Relinquish(pParentDir);
            break;
        }

        Inode_Relinquish(pCurDir);
        pCurDir = pParentDir;
    }

    Inode_Relinquish(pCurDir);
    return r;
}

// Renames the file or directory at 'oldPath' to the new location 'newPath'.
// The rename lock serializes all renames. Inodes are locked in this order to
// stay compatible with path resolution, create and unlink (directory before
// its descendants): the parent directory that is an ancestor of the other one
// first (if any), then the other parent directory, then the source node, then
// the destination node. Everything is validated before the first change. An
// existing destination node is replaced by the filesystem's move/rename
// operation (atomically if the filesystem supports it).
errno_t FSOperation_Rename(FSOperationRef _Nonnull self, const char* oldPath, const char* newPath)
{
    decl_try_err();
    ResolvedPath or = {NULL};
    ResolvedPath nr = {NULL};
    DirectoryEntryInsertionHint dih;
    InodeRef oldDir = NULL;
    InodeRef oldNode = NULL;
    InodeRef newDir = NULL;
    InodeRef newNode = NULL;
    InodeRef lockedNodes[4];
    int lockedNodeCount = 0;
    bool hasRenameLock = false;

    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_PredecessorOfTarget, oldPath, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &or));
    try(FileHierarchy_AcquireNodeForPath(self->fileHierarchy, kPathResolution_PredecessorOfTarget, newPath, self->rootDirectory, self->workingDirectory, self->ruid, self->rgid, &nr));

    const PathComponent* oldName = &or.lastPathComponent;
    const PathComponent* newName = &nr.lastPathComponent;


    // Final path components of . and .. are not supported
    if ((oldName->count == 1 && oldName->name[0] == '.')
        || (oldName->count == 2 && oldName->name[0] == '.' && oldName->name[1] == '.')) {
        throw(EINVAL);
    }
    if ((newName->count == 1 && newName->name[0] == '.')
        || (newName->count == 2 && newName->name[0] == '.' && newName->name[1] == '.')) {
        throw(EINVAL);
    }


    oldDir = or.inode;
    or.inode = NULL;
    newDir = nr.inode;
    nr.inode = NULL;
    const bool isMove = !Inode_Equals(oldDir, newDir);


    // newpath and oldpath have to be in the same filesystem. Check this before
    // we lock anything. The filesystem of an inode never changes.
    if (Inode_GetFilesystem(oldDir) != Inode_GetFilesystem(newDir)) {
        throw(EXDEV);
    }
    FilesystemRef fs = Inode_GetFilesystem(oldDir);


    FileHierarchy_LockRename(self->fileHierarchy);
    hasRenameLock = true;


    // Lock the source and destination parents. An ancestor is locked before its
    // descendants.
    if (isMove && is_same_or_ancestor_of(newDir, oldDir)) {
        ilock_ordered(newDir, lockedNodes, &lockedNodeCount);
        ilock_ordered(oldDir, lockedNodes, &lockedNodeCount);
    }
    else {
        ilock_ordered(oldDir, lockedNodes, &lockedNodeCount);
        if (isMove) {
            ilock_ordered(newDir, lockedNodes, &lockedNodeCount);
        }
    }


    // We must have search permission for both parent directories in order to
    // look up the source and the destination
    try(perm_check_node_access(oldDir, self->ruid, self->rgid, X_OK));
    if (isMove) {
        try(perm_check_node_access(newDir, self->ruid, self->rgid, X_OK));
    }


    // Get the source node. It must exist
    try(Filesystem_AcquireNodeForName(fs, oldDir, oldName, NULL, &oldNode));


    // A trailing slash on either path is only allowed if we're renaming a
    // directory
    if ((or.mustBeDirectory || nr.mustBeDirectory) && !Inode_IsDirectory(oldNode)) {
        throw(ENOTDIR);
    }


    // A directory can not be moved into itself or one of its descendants
    if (isMove && Inode_IsDirectory(oldNode) && is_same_or_ancestor_of(oldNode, newDir)) {
        throw(EINVAL);
    }


    // The destination may exist
    err = Filesystem_AcquireNodeForName(fs, newDir, newName, &dih, &newNode);
    if (err != EOK && err != ENOENT) {
        throw(err);
    }
    err = EOK;

    if (newNode) {
        if (Inode_Equals(oldNode, newNode)) {
            // Source and destination nodes are the same nodes -> do nothing
            goto catch;
        }

        // A directory can only replace a directory and a non-directory can
        // only replace a non-directory
        if (Inode_IsDirectory(oldNode) && !Inode_IsDirectory(newNode)) {
            throw(ENOTDIR);
        }
        if (!Inode_IsDirectory(oldNode) && Inode_IsDirectory(newNode)) {
            throw(EISDIR);
        }

        // The destination can not be an ancestor of the source. It wouldn't be
        // empty.
        if (Inode_IsDirectory(newNode) && is_same_or_ancestor_of(newNode, oldDir)) {
            throw(ENOTEMPTY);
        }
    }


    // Lock the source and destination nodes. Neither of them is an ancestor of
    // the other one or of the parent directories at this point.
    ilock_ordered(oldNode, lockedNodes, &lockedNodeCount);
    if (newNode) {
        ilock_ordered(newNode, lockedNodes, &lockedNodeCount);
    }


    // Source and destination nodes may not be mountpoints
    if (FileHierarchy_IsAttachmentPoint(self->fileHierarchy, oldNode)) {
        throw(EBUSY);
    }
    if (newNode && FileHierarchy_IsAttachmentPoint(self->fileHierarchy, newNode)) {
        throw(EBUSY);
    }


    // Make sure that the parent directories are writeable
    try(perm_check_node_access(oldDir, self->ruid, self->rgid, W_OK));
    if (isMove) {
        try(perm_check_node_access(newDir, self->ruid, self->rgid, W_OK));
    }


    // Moving a directory to a new parent directory updates its '..' entry. This
    // requires write permission for the directory that is moved
    if (isMove && Inode_IsDirectory(oldNode)) {
        try(perm_check_node_access(oldNode, self->ruid, self->rgid, W_OK));
    }


    // Do the move or rename. The filesystem replaces 'newNode' if it exists.
    // This fails with ENOTEMPTY without changing anything if 'newNode' is a
    // non-empty directory.
    if (isMove) {
        err = Filesystem_Move(fs, oldNode, oldDir, newDir, newName, newNode, self->ruid, self->rgid, &dih);
    }
    else {
        err = Filesystem_Rename(fs, oldNode, oldDir, newName, newNode, self->ruid, self->rgid);
    }

catch:
    iunlock_ordered_all(lockedNodes, &lockedNodeCount);
    if (hasRenameLock) {
        FileHierarchy_UnlockRename(self->fileHierarchy);
    }

    Inode_Relinquish(newNode);
    Inode_Relinquish(newDir);
    Inode_Relinquish(oldNode);
    Inode_Relinquish(oldDir);
    
    ResolvedPath_Deinit(&nr);
    ResolvedPath_Deinit(&or);
    
    return err;
}
