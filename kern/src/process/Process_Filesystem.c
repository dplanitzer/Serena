// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include <filemanager/FileHierarchy.h>
#include <filesystem/Inode.h>
#include <handler/InodeHandler.h>
#include <kpi/dir.h>
#include <kpi/fd.h>
#include <security/perm_check.h>


uid_t Process_GetUserId(ProcessRef _Nonnull self)
{
    mtx_lock(&self->fs_mtx);
    const uid_t uid = self->ruid;
    mtx_unlock(&self->fs_mtx);

    return uid;
}

gid_t Process_GetGroupId(ProcessRef _Nonnull self)
{
    mtx_lock(&self->fs_mtx);
    const gid_t gid = self->rgid;
    mtx_unlock(&self->fs_mtx);

    return gid;
}

errno_t Process_SetOwner(ProcessRef _Nonnull self, uid_t uid, gid_t gid)
{
    decl_try_err();

    if (uid == (uid_t)-1 || gid == (gid_t)-1) {
        // -1 means "leave unchanged" in fs_setowner() and is not a valid id
        return EINVAL;
    }

    // Check and change the identity in one go. Otherwise two vcpus that call us at
    // the same time could both pass the check
    mtx_lock(&self->fs_mtx);
    err = perm_check_proc_set_owner(self->ruid);
    if (err == EOK) {
        self->ruid = uid;
        self->rgid = gid;
    }
    mtx_unlock(&self->fs_mtx);

    return err;
}

errno_t Process_AcquireWorkingDirectory(ProcessRef _Nonnull self, int wd, InodeRef _Nullable * _Nonnull pOutDir)
{
    decl_try_err();
    HandlerRef hnd = NULL;

    *pOutDir = NULL;

    if (wd == FD_CWD) {
        return EOK;
    }

    err = HandlerTable_CopyHandler(&self->HandlerTable, wd, &hnd, NULL);
    if (err != EOK) {
        return err;
    }

    // Only an InodeHandler is of type FD_TYPE_INODE
    if (Handler_GetType(hnd) == FD_TYPE_INODE && Inode_IsDirectory(InodeHandler_GetInode(hnd))) {
        *pOutDir = Inode_Reacquire(InodeHandler_GetInode(hnd));
    }
    else {
        err = ENOTDIR;
    }
    Object_Release(hnd);

    return err;
}

errno_t Process_CaptureFSOperationStateWithDirectory(ProcessRef _Nonnull self, InodeRef _Nullable wdir, FSOperationRef _Nonnull fsop)
{
    decl_try_err();

    mtx_lock(&self->fs_mtx);
    if (self->fs_hierarchy) {
        if (wdir == NULL) {
            wdir = self->fs_cwd;
        }
        FSOperation_Init(fsop, self->fs_hierarchy, self->ruid, self->rgid, self->fs_root_dir, wdir, self->fs_umask);
    }
    else {
        err = ESRCH;
    }
    mtx_unlock(&self->fs_mtx);

    return err;
}

errno_t Process_CaptureFSOperationState(ProcessRef _Nonnull self, int wd, FSOperationRef _Nonnull fsop)
{
    decl_try_err();
    InodeRef wdir = NULL;

    // Look up the working directory override first since 'fs_mtx' is a leaf lock
    err = Process_AcquireWorkingDirectory(self, wd, &wdir);
    if (err == EOK) {
        err = Process_CaptureFSOperationStateWithDirectory(self, wdir, fsop);
        Inode_Relinquish(wdir);
    }

    return err;
}

errno_t Process_SetWorkingDirectoryPath(ProcessRef _Nonnull self, const char* _Nonnull path)
{
    decl_try_err();
    FSOperation fsop;
    InodeRef newCwd = NULL;
    InodeRef oldCwd = NULL;

    try(Process_CaptureFSOperationState(self, FD_CWD, &fsop));
    err = FSOperation_AcquireDirectoryForPath(&fsop, path, &newCwd);
    FSOperation_Deinit(&fsop);
    throw_iferr(err);


    mtx_lock(&self->fs_mtx);
    if (self->fs_hierarchy) {
        oldCwd = self->fs_cwd;
        self->fs_cwd = newCwd;
        newCwd = NULL;
    }
    else {
        err = ESRCH;
    }
    mtx_unlock(&self->fs_mtx);

catch:
    // Relinquishing may write an inode back to disk. Do it without holding the lock
    Inode_Relinquish(oldCwd);
    Inode_Relinquish(newCwd);

    return err;
}

errno_t Process_SetRootDirectoryPath(ProcessRef _Nonnull self, const char* _Nonnull path)
{
    decl_try_err();
    FSOperation fsop;
    InodeRef newRoot = NULL;
    InodeRef newCwd = NULL;
    InodeRef oldRoot = NULL;
    InodeRef oldCwd = NULL;

    try(Process_CaptureFSOperationState(self, FD_CWD, &fsop));
    err = FSOperation_AcquireDirectoryForPath(&fsop, path, &newRoot);
    if (err == EOK && !FSOperation_IsWorkingDirectoryInside(&fsop, newRoot)) {
        // The working directory would end up outside of the new root directory.
        // Move it to the new root directory
        newCwd = Inode_Reacquire(newRoot);
    }
    FSOperation_Deinit(&fsop);
    throw_iferr(err);


    // Nobody else changes the root or working directory of a process that has
    // not been started yet. So the working directory we checked above is still
    // the current one.
    mtx_lock(&self->fs_mtx);
    if (self->fs_hierarchy) {
        oldRoot = self->fs_root_dir;
        self->fs_root_dir = newRoot;
        newRoot = NULL;

        if (newCwd) {
            oldCwd = self->fs_cwd;
            self->fs_cwd = newCwd;
            newCwd = NULL;
        }
    }
    else {
        err = ESRCH;
    }
    mtx_unlock(&self->fs_mtx);

catch:
    // Relinquishing may write an inode back to disk. Do it without holding the lock
    Inode_Relinquish(oldCwd);
    Inode_Relinquish(oldRoot);
    Inode_Relinquish(newCwd);
    Inode_Relinquish(newRoot);

    return err;
}

void Process_SetUMask(ProcessRef _Nonnull self, fs_perms_t umask)
{
    mtx_lock(&self->fs_mtx);
    self->fs_umask = umask & 0777;
    mtx_unlock(&self->fs_mtx);
}

errno_t Process_GetPathForDriver(ProcessRef _Nonnull self, IODriverRef _Nonnull driver, char* _Nonnull buf, size_t bufSize)
{
    decl_try_err();
    FSOperation fsop;

    if ((err = Process_CaptureFSOperationState(self, FD_CWD, &fsop)) == EOK) {
        err = FSOperation_GetPathForDriver(&fsop, driver, buf, bufSize);
        FSOperation_Deinit(&fsop);
    }

    return err;
}

void _proc_release_fs_state(ProcessRef _Nonnull self)
{
    mtx_lock(&self->fs_mtx);
    FileHierarchyRef fh = self->fs_hierarchy;
    InodeRef rootDir = self->fs_root_dir;
    InodeRef cwd = self->fs_cwd;

    // The user and group id and the umask stay valid. A zombie still reports them
    self->fs_hierarchy = NULL;
    self->fs_root_dir = NULL;
    self->fs_cwd = NULL;
    mtx_unlock(&self->fs_mtx);

    // Relinquishing may write an inode back to disk. Do it without holding the lock
    Inode_Relinquish(cwd);
    Inode_Relinquish(rootDir);
    Object_Release(fh);
}
