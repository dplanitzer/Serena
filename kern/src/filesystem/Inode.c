// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "Inode.h"
#include "Filesystem.h"
#include "FSUtilities.h"
#include <handler/InodeHandler.h>
#include <security/perm_check.h>

typedef void (*deinit_impl_t)(void* _Nonnull self);



errno_t Inode_Create(Class* _Nonnull pClass,
    FilesystemRef _Nonnull pFS,
    ino_t id,
    fs_ftype_t fileType,
    fs_perms_t fsperms,
    uid_t uid,
    gid_t gid,
    int linkCount,
    off_t size,
    const nanotime_t* _Nonnull accessTime,
    const nanotime_t* _Nonnull modTime,
    const nanotime_t* _Nonnull statusChangeTime,
    ino_t pnid,
    InodeRef _Nullable * _Nonnull pOutNode)
{
    InodeRef self;

    const errno_t err = FSAllocateCleared(pClass->instanceSize, (void**) &self);
    if (err == EOK) {
        self->super.clazz = pClass;
        self->useCount = 0;
        self->state = kInodeState_Reading;

        mtx_init(&self->mtx);
        self->accessTime = *accessTime;
        self->modificationTime = *modTime;
        self->statusChangeTime = *statusChangeTime;
        self->size = size;
        self->filesystem = pFS;
        self->inid = id;
        self->pnid = pnid;
        self->linkCount = linkCount;
        self->fileType = fileType;
        self->permissions = fsperms;
        self->uid = uid;
        self->gid = gid;
        self->flags = 0;
    }
    *pOutNode = self;
    return err;
}

void Inode_deinit(InodeRef _Nonnull self)
{
}

static void _Inode_Deinit(InodeRef _Nonnull self)
{
    deinit_impl_t pPrevImpl = NULL;
    Class* pCurClass = classof(self);

    for(;;) {
        deinit_impl_t pCurImpl = (deinit_impl_t)implementationof(deinit, Inode, pCurClass);
        
        if (pCurImpl != pPrevImpl) {
            pCurImpl(self);
            pPrevImpl = pCurImpl;
        }

        if (pCurClass == class(Inode)) {
            break;
        }

        pCurClass = pCurClass->super;
        if (pCurClass == NULL) {
            // Not an Inode subclass
            abort();
        }
    }
}

void Inode_Destroy(InodeRef _Nullable self)
{
    if (self) {
        _Inode_Deinit(self);

        self->filesystem = NULL;
        mtx_deinit(&self->mtx);
        FSDeallocate(self);
    }
}

// Writes the inode back to disk. Pending timestamp updates are resolved to the
// current time first so that the in-memory timestamps match what is written to
// disk. The node stays marked as modified if the write back fails, so that a
// later write back tries again. We only mark the status as changed in this case
// because the access and modification times have already been resolved.
errno_t Inode_Writeback(InodeRef _Nonnull _Locked self)
{
    const uint32_t mflags = self->flags & (kInodeFlag_Accessed | kInodeFlag_Updated | kInodeFlag_StatusChanged);

    if (mflags != 0) {
        nanotime_t now;

        FSGetCurrentTime(&now);
        if ((mflags & kInodeFlag_Accessed) != 0) {
            self->accessTime = now;
        }
        if ((mflags & kInodeFlag_Updated) != 0) {
            self->modificationTime = now;
        }
        if ((mflags & kInodeFlag_StatusChanged) != 0) {
            self->statusChangeTime = now;
        }
        self->flags &= ~mflags;
    }

    const errno_t err = Filesystem_OnWritebackNode(self->filesystem, self);
    if (err != EOK && mflags != 0) {
        self->flags |= kInodeFlag_StatusChanged;
    }

    return err;
}

void Inode_Unlink(InodeRef _Nonnull self)
{
    if (self->linkCount > 0) {
        self->linkCount--;
    }
}

// Returns true if the receiver and 'pOther' are the same node; false otherwise
bool Inode_Equals(InodeRef _Nonnull self, InodeRef _Nonnull pOther)
{
    return self->inid == pOther->inid
        && Filesystem_GetId(self->filesystem) == Filesystem_GetId(pOther->filesystem);
}

errno_t Inode_Relinquish(InodeRef _Nullable self)
{
    decl_try_err();

    if (self) {
        err = Filesystem_RelinquishNode(self->filesystem, self);
    }
    return err;
}

errno_t Inode_UnlockRelinquish(InodeRef _Nullable _Locked self)
{
    decl_try_err();

    if (self) {
        Inode_Unlock(self);
        err = Filesystem_RelinquishNode(self->filesystem, self);
    }
    return err;
}

errno_t Inode_createHandler(InodeRef _Nonnull self, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    switch (Inode_GetFileType(self)) {
        case FS_FTYPE_DIR:
            return InodeHandler_Create(self, O_RDONLY, pOutHandler);

        case FS_FTYPE_REG:
            return InodeHandler_Create(self, flags, pOutHandler);

        default:
            *pOutHandler = NULL;
            return EPERM;
    }
}

ObjectRef _Nullable Inode_getResource(InodeRef _Nonnull _Locked self)
{
    return NULL;
}

void Inode_getAttributes(InodeRef _Nonnull _Locked self, fs_attr_t* _Nonnull attr)
{
    nanotime_t now;

    if (Inode_IsModified(self)) {
        FSGetCurrentTime(&now);
    }

    if (Inode_IsAccessed(self)) {
        attr->acc_time = now;
    } else {
        attr->acc_time = self->accessTime;
    }
    if (Inode_IsUpdated(self)) {
        attr->mod_time = now;
    } else {
        attr->mod_time = self->modificationTime;
    }
    if (Inode_IsStatusChanged(self)) {
        attr->chg_time = now;
    } else {
        attr->chg_time = self->statusChangeTime;
    }
    
    attr->size = self->size;
    attr->uid = self->uid;
    attr->gid = self->gid;
    attr->file_type = self->fileType;
    attr->permissions = self->permissions;
    attr->nlink = self->linkCount;
    attr->fsid = Filesystem_GetId(self->filesystem);
    attr->ino = self->inid;
    attr->blk_size = Filesystem_GetNodeBlockSize(self->filesystem, self);
    attr->blocks = (attr->blk_size > 0) ? ((attr->size + (attr->blk_size - 1)) / attr->blk_size) : 0;
}

void Inode_setPermissions(InodeRef _Nonnull _Locked self, fs_perms_t fsperms)
{
    self->permissions = fsperms & 0777;
    Inode_SetModified(self, kInodeFlag_StatusChanged);
}

void Inode_setOwner(InodeRef _Nonnull _Locked self, uid_t uid, gid_t gid)
{
    if (uid != (uid_t)-1) {
        self->uid = uid;
    }
    if (gid != (gid_t)-1) {
        self->gid = gid;
    }
    Inode_SetModified(self, kInodeFlag_StatusChanged);
}

void Inode_setTimes(InodeRef _Nonnull _Locked self, const nanotime_t times[_Nullable 2])
{
    const long acc_ns = (times) ? times[FS_TIMFLD_ACC].tv_nsec : FS_TIME_NOW;
    const long mod_ns = (times) ? times[FS_TIMFLD_MOD].tv_nsec : FS_TIME_NOW;

    // Clear a pending access/update flag of a time that we set here. Otherwise
    // the next write back would replace the time with the current time
    if (acc_ns != FS_TIME_OMIT) {
        if (acc_ns != FS_TIME_NOW) {
            self->accessTime = times[FS_TIMFLD_ACC];
        }
        else {
            FSGetCurrentTime(&self->accessTime);
        }
        self->flags &= ~kInodeFlag_Accessed;
    }
    if (mod_ns != FS_TIME_OMIT) {
        if (mod_ns != FS_TIME_NOW) {
            self->modificationTime = times[FS_TIMFLD_MOD];
        }
        else {
            FSGetCurrentTime(&self->modificationTime);
        }
        self->flags &= ~kInodeFlag_Updated;
    }
    Inode_SetModified(self, kInodeFlag_StatusChanged);
}

errno_t Inode_read(InodeRef _Nonnull _Locked self, off_t* _Nonnull pOffset, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    return EINVAL;
}

errno_t Inode_write(InodeRef _Nonnull _Locked self, off_t* _Nonnull pOffset, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    return EINVAL;
}

errno_t Inode_truncate(InodeRef _Nonnull _Locked self, off_t length)
{
    return EINVAL;
}

errno_t Inode_preallocate(InodeRef _Nonnull _Locked self, off_t size, int flags)
{
    return EINVAL;
}


any_subclass_func_defs(Inode,
func_def(deinit, Inode)
func_def(createHandler, Inode)
func_def(getResource, Inode)
func_def(getAttributes, Inode)
func_def(setPermissions, Inode)
func_def(setOwner, Inode)
func_def(setTimes, Inode)
func_def(read, Inode)
func_def(write, Inode)
func_def(truncate, Inode)
func_def(preallocate, Inode)
);
