//
//  SerenaFS_Inode.c
//  kernel
//
//  Created by Dietmar Planitzer on 11/11/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "SerenaFSPriv.h"
#include "SfsDirectory.h"
#include "SfsRegularFile.h"
#include <ext/endian.h>


errno_t SerenaFS_createNode(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked dir, const PathComponent* _Nonnull name, sfs_insertion_hint_t* _Nullable pDirInsertionHint, uid_t uid, gid_t gid, fs_ftype_t ftype, fs_perms_t fsperms, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(self);
    nanotime_t now;
    ino_t parentInodeId = Inode_GetId(dir);
    blkno_t inodeLba = 0;
    blkno_t dirContLba = 0;
    off_t fileSize = 0ll;
    InodeRef pNode = NULL;
    bool isEntryInserted = false;
    FSBlock blk = {0};
    const sfs_itype_t itype = SfsITypeFromFileType(ftype);
    const sfs_perm_t iperms = SfsPermissionsFromFsPerms(fsperms);

    if (itype == 0) {
        *pOutNode = NULL;
        return EINVAL;
    }


    FSGetCurrentTime(&now);

    try(SfsDirectory_CanAcceptEntry(dir, name, itype));
    try(SfsAllocator_Allocate(&self->blockAllocator, &inodeLba));
    
    if (itype == kSFSInode_Directory) {
        // Write the initial directory content. These are just the '.' and '..'
        // entries
        try(SfsAllocator_Allocate(&self->blockAllocator, &dirContLba));

        try(FSContainer_MapBlock(fsContainer, dirContLba, kMapBlock_Cleared, &blk));
        sfs_dirent_t* dep = (sfs_dirent_t*)blk.data;
        dep[0].id = htobe32(inodeLba);
        dep[0].len = 1;
        dep[0].filename[0] = '.';
        dep[1].id = htobe32(parentInodeId);
        dep[1].len = 2;
        dep[1].filename[0] = '.';
        dep[1].filename[1] = '.';
        FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_Deferred);
        blk.token = 0;

        fileSize = 2 * sizeof(sfs_dirent_t);
    }


    try(FSContainer_MapBlock(fsContainer, inodeLba, kMapBlock_Cleared, &blk));
    sfs_inode_t* ip = (sfs_inode_t*)blk.data;
    ip->size = htobe64(fileSize);
    ip->accessTime.tv_sec = htobe32(now.tv_sec);
    ip->accessTime.tv_nsec = htobe32(now.tv_nsec);
    ip->modificationTime.tv_sec = ip->accessTime.tv_sec;
    ip->modificationTime.tv_nsec = ip->accessTime.tv_nsec;
    ip->statusChangeTime.tv_sec = ip->accessTime.tv_sec;
    ip->statusChangeTime.tv_nsec = ip->accessTime.tv_nsec;
    ip->signature = htobe32(kSFSSignature_Inode);
    ip->id = htobe32(inodeLba);
    ip->pnid = htobe32(parentInodeId);
    ip->linkCount = htobe32(1);
    ip->uid = htobe32(uid);
    ip->gid = htobe32(gid);
    ip->type = htobe16(itype);
    ip->permissions = htobe16(iperms);
    ip->bmapType = kSFSBlockMap_Tree;
    ip->bmap.direct[0] = htobe32(dirContLba);
    FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_Deferred);
    blk.token = 0;


    try(Filesystem_AcquireNodeWithId((FilesystemRef)self, (ino_t)inodeLba, &pNode));
    Inode_Lock(pNode);
    err = SfsDirectory_InsertEntry(dir, name, pNode, pDirInsertionHint);
    if (err == EOK) {
        isEntryInserted = true;
        Inode_Writeback(dir);
    }
    Inode_Unlock(pNode);
    throw_iferr(err);

    try(SfsAllocator_CommitToDisk(&self->blockAllocator, fsContainer));

    *pOutNode = pNode;
    return EOK;

catch:
    if (pNode) {
        // The node owns its inode and directory content blocks now. Drop its
        // link count to 0 so that relinquishing it deletes the node and frees
        // these blocks. We must not free them a second time below
        Inode_Lock(pNode);
        if (isEntryInserted) {
            // Removes the directory entry and drops the link count to 0. The
            // node stays alive if the entry can not be removed
            Filesystem_Unlink((FilesystemRef)self, pNode, dir);
        }
        else {
            Inode_Unlink(pNode);
            Inode_SetModified(pNode, kInodeFlag_StatusChanged);
        }
        Inode_Unlock(pNode);
        Filesystem_RelinquishNode((FilesystemRef)self, pNode);

        dirContLba = 0;
        inodeLba = 0;
    }

    if (dirContLba != 0) {
        SfsAllocator_Deallocate(&self->blockAllocator, dirContLba);
    }
    if (inodeLba != 0) {
        SfsAllocator_Deallocate(&self->blockAllocator, inodeLba);
    }
    SfsAllocator_CommitToDisk(&self->blockAllocator, fsContainer);
    *pOutNode = NULL;

    return err;
}

errno_t SerenaFS_onAcquireNode(SerenaFSRef _Nonnull self, ino_t id, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(self);
    const blkno_t lba = (blkno_t)id;
    Class* pClass;
    InodeRef pNode = NULL;
    FSBlock blk = {0};

    // The inode id comes from a directory entry on the disk. Don't follow it if
    // it points outside the volume or to the FS metadata
    if ((ino_t)lba != id || !SfsAllocator_IsDataLba(&self->blockAllocator, lba)) {
        throw(EIO);
    }

    try(FSContainer_MapBlock(fsContainer, lba, kMapBlock_ReadOnly, &blk));

    const sfs_inode_t* ip = (const sfs_inode_t*)blk.data;
    if (be32toh(ip->signature) != kSFSSignature_Inode || be32toh(ip->id) != id || ip->bmapType != kSFSBlockMap_Tree) {
        throw(EIO);
    }

    switch (be16toh(ip->type)) {
        case kSFSInode_Directory:
            pClass = class(SfsDirectory);
            break;

        case kSFSInode_RegularFile:
            pClass = class(SfsRegularFile);
            break;

        default:
            throw(EIO);
            break;
    }

    err = SfsFile_Create(pClass, self, id, ip, &pNode);

catch:
    FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_None);
    *pOutNode = pNode;
    return err;
}

errno_t SerenaFS_onWritebackNode(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pNode)
{
    FSContainerRef fsContainer = Filesystem_GetContainer(self);
    const blkno_t lba = (blkno_t)Inode_GetId(pNode);
    const bool doDelete = (Inode_GetLinkCount(pNode) == 0) ? true : false;
    FSBlock blk = {0};

    // Remove the file content if the file should be deleted
    if (doDelete) {
        // linkCount == 0 at this point
        SfsFile_Trim((SfsFileRef)pNode, 0ll);
        Inode_SetModified(pNode, kInodeFlag_Updated | kInodeFlag_StatusChanged);
    }


    // Write the inode meta-data back to disk
    const errno_t err = FSContainer_MapBlock(fsContainer, lba, kMapBlock_Replace, &blk);
    if (err == EOK) {
        SfsFile_Serialize(pNode, (sfs_inode_t*)blk.data);
        FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_Deferred);
    }


    // Free the inode block and flush the modified allocation bitmap back to
    // disk if we delete the inode
    if (doDelete) {
        SfsAllocator_Deallocate(&self->blockAllocator, lba);
        SfsAllocator_CommitToDisk(&self->blockAllocator, fsContainer);
    }

    return err;
}
