// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "SerenaFSPriv.h"
#include <assert.h>
#include <string.h>
#include <ext/bit.h>
#include <ext/endian.h>


// Creates an instance of SerenaFS.
errno_t SerenaFS_Create(FSContainerRef _Nonnull pContainer, SerenaFSRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    SerenaFSRef self;
    
    try(Filesystem_Create(&kSerenaFSClass, pContainer, (FilesystemRef*)&self));
    mtx_init(&self->moveLock);
    SfsAllocator_Init(&self->blockAllocator);

    *pOutSelf = self;
    return EOK;

catch:
    *pOutSelf = NULL;
    return err;
}

void SerenaFS_deinit(SerenaFSRef _Nonnull self)
{
    FSDeallocate(self->emptyReadOnlyBlock);
    self->emptyReadOnlyBlock = NULL;
    
    mtx_deinit(&self->moveLock);
    SfsAllocator_Deinit(&self->blockAllocator);
}

errno_t SerenaFS_onStart(SerenaFSRef _Nonnull self, const char* _Nonnull params, FSProperties* _Nonnull pOutProps)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(self);
    FSBlock blk = {0};

    // Make sure that the disk partition actually contains a SerenaFS that we
    // know how to handle. We return ENOFS if it doesn't. EIO means that the disk
    // could not be read and thus we don't know what's on it.
    const blkcnt_t fscBlockCount = FSContainer_GetBlockCount(fsContainer);
    const size_t fscBlockSize = FSContainer_GetBlockSize(fsContainer);
    const bool fscIsReadOnly = FSContainer_IsReadOnly(fsContainer);

    if (fscBlockCount < kSFSVolume_MinBlockCount) {
        throw(ENOFS);
    }
    if (fscBlockSize > UINT16_MAX) {
        throw(ENOFS);
    }


    // Establish the default settings
    self->mountFlags.isAccessUpdateOnReadEnabled = 1;


    // Get the volume header block
    try(FSContainer_MapBlock(fsContainer, kSFSVolume_HeaderBno, kMapBlock_ReadOnly, &blk));
    const sfs_vol_header_t* vhp = (const sfs_vol_header_t*)blk.data;
    const uint32_t signature = be32toh(vhp->signature);
    const uint32_t version = be32toh(vhp->version);
    const uint32_t blockSize = be32toh(vhp->volBlockSize);

    if (signature != kSFSSignature_SerenaFS || version != kSFSVersion_v0_2) {
        throw(ENOFS);
    }
    if (blockSize != fscBlockSize || blockSize < kSFSVolume_MinBlockSize) {
        throw(ENOFS);
    }
    if (vhp->dirType != kSFSDirectory_Distributed) {
        throw(ENOFS);
    }


    // Allocate an empty read-only block for zero-fill reads
    try(FSAllocateCleared(blockSize, (void**)&self->emptyReadOnlyBlock));

    
    // Get the root directory id
    pOutProps->rootDirectoryId = (ino_t) be32toh(vhp->lbaRootDir);
    pOutProps->isReadOnly = false;


    // Cache the allocation bitmap in RAM
    try(SfsAllocator_Start(&self->blockAllocator, fsContainer, vhp, blockSize));

    if (!SfsAllocator_IsDataLba(&self->blockAllocator, (blkno_t)pOutProps->rootDirectoryId)) {
        throw(ENOFS);
    }


    // Calculate various parameters that depend on the concrete disk block size
    self->blockSize = blockSize;
    self->blockShift = log2_ceil_sz(blockSize);
    self->blockMask = blockSize - 1;
    self->indirectBlockEntryCount = blockSize / sizeof(sfs_bno_t);


    // Calculate the number of file blocks that each level of the block map tree
    // can map and the resulting max file size. The fba of a file block must fit
    // in a sfs_bno_t
    uint64_t maxBlockCount = kSFSDirectBlockPointersCount;

    self->indirectShift = self->blockShift - 2;     // log2(blockSize / sizeof(sfs_bno_t))
    for (size_t i = 0; i < kSFSIndirectBlockPointersCount; i++) {
        const uint64_t cap = ((uint64_t)1) << ((i + 1) * self->indirectShift);

        self->indirectCapacity[i] = cap;
        maxBlockCount += cap;
    }
    // 2^32 fbas. Computed this way because vbcc mis-folds 64bit constant
    // expressions like (uint64_t)UINT32_MAX + 1
    uint64_t fbaCount = 65536;
    fbaCount *= fbaCount;
    if (maxBlockCount > fbaCount) {
        maxBlockCount = fbaCount;
    }
    self->maxFileSize = (off_t)(maxBlockCount * (uint64_t)blockSize);


    // XXX should be drive->is_readonly || mount-params->is_readonly
    if (fscIsReadOnly || (be32toh(vhp->attributes) & kSFSVolAttrib_ReadOnly) == kSFSVolAttrib_ReadOnly) {
        pOutProps->isReadOnly = true;
    }
    
#ifdef __SERENA__
    // XXX disabled updates to the access dates for now as long as there's no
    // XXX disk cache and no boot-from-HD support
    self->mountFlags.isAccessUpdateOnReadEnabled = 0;
#endif

catch:
    FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_None);

    // Undo everything on failure. The filesystem stays in idle state and
    // someone may try to start it again
    if (err != EOK) {
        SfsAllocator_Stop(&self->blockAllocator);
        FSDeallocate(self->emptyReadOnlyBlock);
        self->emptyReadOnlyBlock = NULL;
    }

    return err;
}

errno_t SerenaFS_onStop(SerenaFSRef _Nonnull self)
{
    SfsAllocator_CommitToDisk(&self->blockAllocator, Filesystem_GetContainer(self));
    SfsAllocator_Stop(&self->blockAllocator);

    return EOK;
}

errno_t SerenaFS_getInfo(SerenaFSRef _Nonnull self, int flavor, fs_info_ref _Nonnull pOutInfo)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(self);

    switch (flavor) {
        case FS_INFO_BASIC: {
            fs_basic_info_t* ip = pOutInfo;

            ip->capacity = FSContainer_GetBlockCount(fsContainer);
            ip->count = SfsAllocator_GetAllocatedBlockCount(&self->blockAllocator);
            ip->blockSize = FSContainer_GetBlockSize(fsContainer);
            ip->fsid = Filesystem_GetId(self);
            ip->flags = 0;
            if (Filesystem_IsReadOnly(self)) {
                ip->flags |= FS_FLAG_READ_ONLY;
            }
            memcpy(ip->type, "sefs", 5);
            break;
        }

        default:
            err = FSContainer_GetInfo(fsContainer, flavor, pOutInfo);
            break;
    }

    return err;
}

static errno_t copyout_label(SerenaFSRef _Nonnull self, char* _Nonnull buf, size_t bufSize)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(self);
    FSBlock blk = {0};

    if (bufSize < 1) {
        return EINVAL;
    }

    err = FSContainer_MapBlock(fsContainer, kSFSVolume_HeaderBno, kMapBlock_ReadOnly, &blk);
    if (err == EOK) {
        const sfs_vol_header_t* vhp = (const sfs_vol_header_t*)blk.data;

        if (vhp->labelLength > kSFSMaxVolumeLabelLength) {
            // Corrupted volume header
            *buf = '\0';
            err = EIO;
        }
        else if (bufSize >= (vhp->labelLength + 1)) {
            memcpy(buf, vhp->label, vhp->labelLength);
            buf[vhp->labelLength] = '\0';
        }
        else {
            *buf = '\0';
            err = ERANGE;
        }

        FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_None);
    }
    else {
        *buf = '\0';
    }

    return err;
}

errno_t SerenaFS_getProperty(SerenaFSRef _Nonnull self, int flavor, char* _Nonnull buf, size_t bufSize)
{
    decl_try_err();

    switch (flavor) {
        case FS_PROP_LABEL:
            err = copyout_label(self, buf, bufSize);
            break;

        default:
            err = FSContainer_GetProperty(Filesystem_GetContainer(self), flavor, buf, bufSize);
            break;
    }

    return err;
}

errno_t SerenaFS_setLabel(SerenaFSRef _Nonnull self, const char* _Nonnull buf)
{
    // XXX implement me
    return ENOTSUP;
}

static errno_t SerenaFS_unlinkCore(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pNodeToUnlink, InodeRef _Nonnull _Locked dir)
{
    decl_try_err();

    // Remove the directory entry in the parent directory
    try(SfsDirectory_RemoveEntry(dir, pNodeToUnlink));
    Inode_Writeback(dir);
    SfsAllocator_CommitToDisk(&self->blockAllocator, Filesystem_GetContainer(self));


    // Unlink the node itself
    Inode_Unlink(pNodeToUnlink);
    Inode_SetModified(pNodeToUnlink, kInodeFlag_StatusChanged);

catch:
    return err;
}

// Unlink the node 'target' which is an immediate child of 'dir'.
// Both nodes are guaranteed to be members of the same filesystem. 'pNode'
// is guaranteed to exist and that it isn't a mountpoint and not the root
// node of the filesystem.
// This function must validate that that if 'pNode' is a directory, that the
// directory is empty (contains nothing except "." and "..").
errno_t SerenaFS_unlink(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked target, InodeRef _Nonnull _Locked dir)
{
    decl_try_err();

    // A directory must be empty in order to be allowed to unlink it
    if (Inode_IsDirectory(target) && SfsDirectory_IsNotEmpty(target)) {
        throw(ENOTEMPTY);
    }


    try(SerenaFS_unlinkCore(self, target, dir));

catch:
    return err;
}

errno_t SerenaFS_link(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pSrcNode, InodeRef _Nonnull _Locked pDstDir, const PathComponent* _Nonnull name, uid_t uid, gid_t gid, const DirectoryEntryInsertionHint* _Nonnull pDirInstHint)
{
    decl_try_err();

    try(SfsDirectory_CanAcceptEntry(pDstDir, name, SfsFile_GetIType(pSrcNode)));
    try(SfsDirectory_InsertEntry(pDstDir, name, pSrcNode, (sfs_insertion_hint_t*)pDirInstHint->data));
    Inode_Writeback(pDstDir);

    Inode_Link(pSrcNode);
    Inode_SetModified(pSrcNode, kInodeFlag_StatusChanged);

catch:
    return err;
}

// Moves (or renames if 'pSrcDir' == 'pDstDir') the node 'pSrcNode' to the
// existing entry 'pNewName' of 'pDstDir'. This entry currently refers to
// 'pReplacedNode'. The existing entry is reused: we just replace its inode id.
// So no directory space has to be allocated and the steps that may fail are
// ordered so that a failure in any step can be undone:
// 1) re-point the '..' entry of a moved directory to the new parent
// 2) point the destination entry to 'pSrcNode'
// 3) remove the entry of 'pSrcNode' from 'pSrcDir'
// The link count of the destination directory stays the same if a directory is
// moved: the '..' entry of the moved directory replaces the one of the replaced
// directory. SfsDirectory_RemoveEntryAt() decrements the link count of the
// source directory to account for the '..' entry of a moved directory.
static errno_t SerenaFS_replace(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pSrcNode, InodeRef _Nonnull _Locked pSrcDir, InodeRef _Nonnull _Locked pDstDir, const PathComponent* _Nonnull pNewName, InodeRef _Nonnull _Locked pReplacedNode)
{
    decl_try_err();
    const bool isDir = Inode_IsDirectory(pSrcNode);
    const bool isMove = !Inode_Equals(pSrcDir, pDstDir);
    bool didUpdateParent = false;
    bool didSetEntry = false;
    sfs_query_t q;
    sfs_query_result_t qrSrc, qrDst;

    // The FSOperation guarantees this, but let's be careful since a violation
    // would corrupt the directory hierarchy
    if (isDir != Inode_IsDirectory(pReplacedNode)) {
        throw((isDir) ? ENOTDIR : EISDIR);
    }

    // A replaced directory must be empty
    if (Inode_IsDirectory(pReplacedNode) && SfsDirectory_IsNotEmpty(pReplacedNode)) {
        throw(ENOTEMPTY);
    }


    // Locate the source and the destination entries. We have to locate the
    // source entry before we change the destination entry because both refer
    // to 'pSrcNode' after step 2) if this is a rename inside a directory.
    q.kind = kSFSQuery_InodeId;
    q.u.id = Inode_GetId(pSrcNode);
    q.mpc = NULL;
    q.ih = NULL;
    try(SfsDirectory_Query(pSrcDir, &q, &qrSrc));

    q.kind = kSFSQuery_PathComponent;
    q.u.pc = pNewName;
    q.mpc = NULL;
    q.ih = NULL;
    try(SfsDirectory_Query(pDstDir, &q, &qrDst));
    if (qrDst.id != Inode_GetId(pReplacedNode)) {
        throw(EIO);
    }


    // Step 1)
    if (isDir && isMove) {
        try(SfsDirectory_UpdateParentEntry(pSrcNode, Inode_GetId(pDstDir)));
        didUpdateParent = true;
    }

    // Step 2)
    try(SfsDirectory_SetEntryId(pDstDir, &qrDst, Inode_GetId(pSrcNode)));
    didSetEntry = true;

    // Step 3)
    try(SfsDirectory_RemoveEntryAt(pSrcDir, &qrSrc, isDir));


    // The replaced node has lost its directory entry
    Inode_Unlink(pReplacedNode);
    Inode_SetModified(pReplacedNode, kInodeFlag_StatusChanged);

    Inode_SetModified(pSrcNode, kInodeFlag_StatusChanged);
    if (isMove) {
        Inode_SetParentId(pSrcNode, Inode_GetId(pDstDir));
    }

    Inode_Writeback(pDstDir);
    if (isMove) {
        Inode_Writeback(pSrcDir);
    }

    // Removing the source entry may have trimmed the source directory
    SfsAllocator_CommitToDisk(&self->blockAllocator, Filesystem_GetContainer(self));
    return EOK;

catch:
    if (didSetEntry) {
        SfsDirectory_SetEntryId(pDstDir, &qrDst, Inode_GetId(pReplacedNode));
    }
    if (didUpdateParent) {
        SfsDirectory_UpdateParentEntry(pSrcNode, Inode_GetId(pSrcDir));
    }
    return err;
}

errno_t SerenaFS_move(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pNode, InodeRef _Nonnull _Locked pSrcDir, InodeRef _Nonnull _Locked pDstDir, const PathComponent* _Nonnull pNewName, InodeRef _Nullable _Locked pReplacedNode, uid_t uid, gid_t gid, const DirectoryEntryInsertionHint* _Nonnull pDirInstHint)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(self);
    const bool isMovingDir = Inode_IsDirectory(pNode);

    // The 'moveLock' ensures that there can be only one operation active at any
    // given time that might move directories around in the filesystem. This ie
    // ensures that the result that we get from calling IsAscendentOfDirectory()
    // stays meaningful while we are busy executing the move.
    mtx_lock(&self->moveLock);

    if (isMovingDir && SfsDirectory_IsAncestorOf(pNode, pDstDir)) {
        // oldpath is an ancestor of newpath (Don't allow moving a directory inside of itself)
        throw(EINVAL);
    }


    // Replace an existing destination node
    if (pReplacedNode) {
        err = SerenaFS_replace(self, pNode, pSrcDir, pDstDir, pNewName, pReplacedNode);
        goto catch;
    }


    // The steps below are ordered so that a failure in any step can be undone
    // and leaves the filesystem as it was before the move:
    // 1) re-point the '..' entry of a directory to the new parent
    // 2) add the new entry to the destination directory
    // 3) remove the old entry from the source directory
    // SfsDirectory_InsertEntry() increments the link count of the destination
    // directory and SfsDirectory_RemoveEntry() decrements the link count of the
    // source directory to account for the '..' entry of a moved directory.
    if (isMovingDir) {
        try(SfsDirectory_UpdateParentEntry(pNode, Inode_GetId(pDstDir)));
    }

    err = SerenaFS_link(self, pNode, pDstDir, pNewName, uid, gid, pDirInstHint);
    if (err != EOK) {
        if (isMovingDir) {
            SfsDirectory_UpdateParentEntry(pNode, Inode_GetId(pSrcDir));
        }
        throw(err);
    }

    err = SerenaFS_unlinkCore(self, pNode, pSrcDir);  // XXX should theoretically be able to use unlink() here. Fails with resource busy because we trigger the empty check on the destination directory
    if (err != EOK) {
        // Undo the link to the destination directory
        SfsDirectory_RemoveEntryWithName(pDstDir, pNewName, isMovingDir);
        Inode_Writeback(pDstDir);
        SfsAllocator_CommitToDisk(&self->blockAllocator, fsContainer);
        Inode_Unlink(pNode);
        if (isMovingDir) {
            SfsDirectory_UpdateParentEntry(pNode, Inode_GetId(pSrcDir));
        }
        throw(err);
    }


    // Re-point the moved inode to its new parent node
    Inode_SetParentId(pNode, Inode_GetId(pDstDir));

catch:
    mtx_unlock(&self->moveLock);
    return err;
}

errno_t SerenaFS_rename(SerenaFSRef _Nonnull self, InodeRef _Nonnull _Locked pSrcNode, InodeRef _Nonnull _Locked pSrcDir, const PathComponent* _Nonnull pNewName, InodeRef _Nullable _Locked pReplacedNode, uid_t uid, gid_t gid)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(self);
    sfs_query_t q;
    sfs_query_result_t qr;
    FSBlock blk = {0};

    if (pNewName->count > kSFSMaxFilenameLength) {
        return ENAMETOOLONG;
    }

    // Replace an existing node with the name 'pNewName'
    if (pReplacedNode) {
        return SerenaFS_replace(self, pSrcNode, pSrcDir, pSrcDir, pNewName, pReplacedNode);
    }

    q.kind = kSFSQuery_InodeId;
    q.u.id = Inode_GetId(pSrcNode);
    q.mpc = NULL;
    q.ih = NULL;
    try(SfsDirectory_Query(pSrcDir, &q, &qr));

    try(FSContainer_MapBlock(fsContainer, qr.lba, kMapBlock_Update, &blk));

    sfs_dirent_t* dep = (sfs_dirent_t*)(blk.data + qr.blockOffset);
    memset(dep->filename, 0, kSFSMaxFilenameLength);
    memcpy(dep->filename, pNewName->name, pNewName->count);
    dep->len = pNewName->count;

    FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_Deferred);

    // Renaming changes the content of the directory and the status of the node
    Inode_SetModified(pSrcDir, kInodeFlag_Updated | kInodeFlag_StatusChanged);
    Inode_SetModified(pSrcNode, kInodeFlag_StatusChanged);

catch:
    return err;
}


class_func_defs(SerenaFS, Filesystem,
override_func_def(deinit, SerenaFS, Object)
override_func_def(onAcquireNode, SerenaFS, Filesystem)
override_func_def(onWritebackNode, SerenaFS, Filesystem)
override_func_def(onStart, SerenaFS, Filesystem)
override_func_def(onStop, SerenaFS, Filesystem)
override_func_def(getInfo, SerenaFS, Filesystem)
override_func_def(getProperty, SerenaFS, Filesystem)
override_func_def(setLabel, SerenaFS, Filesystem)
override_func_def(acquireNodeForName, SerenaFS, Filesystem)
override_func_def(getNameOfNode, SerenaFS, Filesystem)
override_func_def(createNode, SerenaFS, Filesystem)
override_func_def(unlink, SerenaFS, Filesystem)
override_func_def(move, SerenaFS, Filesystem)
override_func_def(rename, SerenaFS, Filesystem)
);
