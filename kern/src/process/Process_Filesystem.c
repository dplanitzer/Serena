//
//  Process_Filesystem.c
//  kernel
//
//  Created by Dietmar Planitzer on 12/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "ProcessPriv.h"
#include <filemanager/FileHierarchy.h>
#include <filesystem/Inode.h>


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

errno_t Process_CaptureFileManagerState(ProcessRef _Nonnull self, FileManagerRef _Nonnull fm)
{
    decl_try_err();

    mtx_lock(&self->fs_mtx);
    if (self->fs_hierarchy) {
        FileManager_Init(fm, self->fs_hierarchy, self->ruid, self->rgid, self->fs_root_dir, self->fs_cwd, self->fs_umask);
    }
    else {
        err = ESRCH;
    }
    mtx_unlock(&self->fs_mtx);

    return err;
}

errno_t Process_SetWorkingDirectoryPath(ProcessRef _Nonnull self, const char* _Nonnull path)
{
    decl_try_err();
    FileManager fm;
    InodeRef newCwd = NULL;
    InodeRef oldCwd = NULL;

    try(Process_CaptureFileManagerState(self, &fm));
    err = FileManager_AcquireDirectoryForPath(&fm, path, &newCwd);
    FileManager_Deinit(&fm);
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
    FileManager fm;
    InodeRef newRoot = NULL;
    InodeRef newCwd = NULL;
    InodeRef oldRoot = NULL;
    InodeRef oldCwd = NULL;

    try(Process_CaptureFileManagerState(self, &fm));
    err = FileManager_AcquireDirectoryForPath(&fm, path, &newRoot);
    if (err == EOK && !FileManager_IsWorkingDirectoryInside(&fm, newRoot)) {
        // The working directory would end up outside of the new root directory.
        // Move it to the new root directory
        newCwd = Inode_Reacquire(newRoot);
    }
    FileManager_Deinit(&fm);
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
    FileManager fm;

    if ((err = Process_CaptureFileManagerState(self, &fm)) == EOK) {
        err = FileManager_GetPathForDriver(&fm, driver, buf, bufSize);
        FileManager_Deinit(&fm);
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
