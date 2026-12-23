// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "FSOperation.h"
#include <filesystem/Filesystem.h>
#include <filesystem/FSUtilities.h>


void FSOperation_Init(FSOperationRef _Nonnull self, FileHierarchyRef _Nonnull pFileHierarchy, uid_t uid, gid_t gid, InodeRef _Nonnull pRootDir, InodeRef _Nonnull pWorkingDir, fs_perms_t umask)
{
    self->fileHierarchy = Object_Retain(pFileHierarchy);
    self->rootDirectory = Inode_Reacquire(pRootDir);
    self->workingDirectory = Inode_Reacquire(pWorkingDir);
    self->umask = umask;
    self->ruid = uid;
    self->rgid = gid;
}

void FSOperation_Deinit(FSOperationRef _Nonnull self)
{
    if (self->workingDirectory) {
        Inode_Relinquish(self->workingDirectory);
        self->workingDirectory = NULL;
    }
    if (self->rootDirectory) {
        Inode_Relinquish(self->rootDirectory);
        self->rootDirectory = NULL;
    }

    if (self->fileHierarchy) {
        Object_Release(self->fileHierarchy);
        self->fileHierarchy = NULL;
    }
}

uid_t FSOperation_GetRealUserId(FSOperationRef _Nonnull self)
{
    return self->ruid;
}

gid_t FSOperation_GetRealGroupId(FSOperationRef _Nonnull self)
{
    return self->rgid;
}
