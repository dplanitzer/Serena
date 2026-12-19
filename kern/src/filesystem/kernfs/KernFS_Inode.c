//
//  KernFS_Inode.c
//  kernel
//
//  Created by Dietmar Planitzer on 12/3/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "KernFSPriv.h"
#include "KfsDirectory.h"
#include "KfsSpecial.h"
#include <driver/IODriver.h>
#include <kpi/attr.h>


static errno_t _KernFS_createNode(KernFSRef _Nonnull self, InodeRef _Nonnull _Locked dir, const PathComponent* _Nonnull name, KfsNodeRef _Nonnull ip, fs_ftype_t ftype, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();

    // Add the node to the inode table first so that the caller's
    // _KernFS_DestroyInode() finds and frees it if we fail below
    _KernFS_AddInode(self, ip);

    try(KfsDirectory_CanAcceptEntry((KfsDirectoryRef)dir, name, ftype));

    Inode_Lock(ip);
    err = KfsDirectory_InsertEntry((KfsDirectoryRef)dir, Inode_GetId(ip), Inode_IsDirectory(ip), name);
    if (err == EOK) {
        Inode_Writeback(dir);
    }
    Inode_Unlock(ip);
    throw_iferr(err);
    
    err = Filesystem_AcquireNodeWithId((FilesystemRef)self, Inode_GetId(ip), pOutNode);
    if (err != EOK) {
        // Remove the directory entry again since the caller destroys the node
        KfsDirectory_RemoveEntry((KfsDirectoryRef)dir, (InodeRef)ip);
        Inode_Writeback(dir);
    }

catch:
    return err;
}

// Creates a new node that has no backing resource and will invoke the provided handler factory function when needed.
errno_t KernFS_CreateHandlerNode(KernFSRef _Nonnull self, InodeRef _Nonnull _Locked dir, const PathComponent* _Nonnull name, const KfsHandlerNodeArgs* _Nonnull args, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    KfsNodeRef ip = NULL;

    err = KfsSpecial_Create(self, KernFS_GetNextAvailableInodeId(self), Inode_GetId(dir), args, &ip);
    if (err == EOK) {
        err = _KernFS_createNode(self, dir, name, ip, FS_FTYPE_DEV, pOutNode);

        if (err != EOK) {
            _KernFS_DestroyInode(self, ip);
        }
    }

    return err;
}

errno_t KernFS_createNode(KernFSRef _Nonnull self, InodeRef _Nonnull _Locked dir, const PathComponent* _Nonnull name, void* _Nullable dirInsertionHint, uid_t uid, gid_t gid, fs_ftype_t ftype, fs_perms_t fsperms, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    KfsNodeRef ip = NULL;

    switch (ftype) {
        case FS_FTYPE_DIR:
            err = KfsDirectory_Create(self, KernFS_GetNextAvailableInodeId(self), fsperms, uid, gid, Inode_GetId(dir), &ip);
            break;

        default:
            err = EPERM;
            break;
    }

    if (err == EOK) {
        err = _KernFS_createNode(self, dir, name, ip, ftype, pOutNode);

        if (err != EOK) {
            _KernFS_DestroyInode(self, ip);
        }
    }

    return err;
}

errno_t KernFS_onAcquireNode(KernFSRef _Nonnull self, ino_t inid, InodeRef _Nullable * _Nonnull pOutNode)
{
    // Caller is holding the seLock
    KfsNodeRef ip = _KernFS_GetInode(self, inid);

    *pOutNode = (InodeRef)ip;
    return (ip) ? EOK : ENODEV;
}

errno_t KernFS_onWritebackNode(KernFSRef _Nonnull self, InodeRef _Nonnull _Locked pNode)
{
    // Nothing to do since KernFS nodes live in memory only. Inode_Writeback()
    // has already resolved pending timestamp updates
    return EOK;
}

void KernFS_onRelinquishNode(KernFSRef _Nonnull self, InodeRef _Nonnull pNode)
{
    // Caller is holding the seLock
    if (Inode_GetLinkCount(pNode) == 0) {
        _KernFS_DestroyInode(self, (KfsNodeRef)pNode);
    }
}
