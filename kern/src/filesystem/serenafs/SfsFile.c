// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "SfsFile.h"
#include "SerenaFSPriv.h"
#include <assert.h>
#include <ext/endian.h>
#include <ext/nanotime.h>
#include <filesystem/FSUtilities.h>


errno_t SfsFile_Create(Class* _Nonnull pClass, SerenaFSRef _Nonnull fs, ino_t inid, const sfs_inode_t* _Nonnull ip, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    SfsFileRef self;
    nanotime_t at, mt, st;

    nanotime_from(&at, be32toh(ip->accessTime.tv_sec), be32toh(ip->accessTime.tv_nsec));
    nanotime_from(&mt, be32toh(ip->modificationTime.tv_sec), be32toh(ip->modificationTime.tv_nsec));
    nanotime_from(&st, be32toh(ip->statusChangeTime.tv_sec), be32toh(ip->statusChangeTime.tv_nsec));

    err = Inode_Create(
        pClass,
        (FilesystemRef)fs,
        inid,
        SfsFileTypeFromIType(be16toh(ip->type)),
        SfsFsPermsFromPermissions(be16toh(ip->permissions)),
        be32toh(ip->uid),
        be32toh(ip->gid),
        be32toh(ip->linkCount),
        be64toh(ip->size),
        &at,
        &mt,
        &st,
        be32toh(ip->pnid),
        (InodeRef*)&self);

    if (err == EOK) {
        self->bmap = ip->bmap;
    }
    *pOutNode = (InodeRef)self;

    return err;
}

void SfsFile_Serialize(InodeRef _Nonnull _Locked pNode, sfs_inode_t* _Nonnull ip)
{
    SfsFileRef self = (SfsFileRef)pNode;
    nanotime_t now;
    
    FSGetCurrentTime(&now);
    const nanotime_t* atp = (Inode_IsAccessed(self)) ? &now : Inode_GetAccessTime(self);
    const nanotime_t* mtp = (Inode_IsUpdated(self)) ? &now : Inode_GetModificationTime(self);
    const nanotime_t* ctp = (Inode_IsStatusChanged(self)) ? &now : Inode_GetStatusChangeTime(self);

    const sfs_itype_t itype = SfsFile_GetIType(self);
    const sfs_perm_t iperms = SfsFile_GetPermissions(self);

    ip->size = htobe64(Inode_GetFileSize(self));
    ip->accessTime.tv_sec = htobe32(atp->tv_sec);
    ip->accessTime.tv_nsec = htobe32(atp->tv_nsec);
    ip->modificationTime.tv_sec = htobe32(mtp->tv_sec);
    ip->modificationTime.tv_nsec = htobe32(mtp->tv_nsec);
    ip->statusChangeTime.tv_sec = htobe32(ctp->tv_sec);
    ip->statusChangeTime.tv_nsec = htobe32(ctp->tv_nsec);
    ip->signature = htobe32(kSFSSignature_Inode);
    ip->id = htobe32(Inode_GetId(pNode));
    ip->pnid = htobe32(Inode_GetParentId(pNode));
    ip->linkCount = htobe32(Inode_GetLinkCount(self));
    ip->uid = htobe32(Inode_GetUserId(self));
    ip->gid = htobe32(Inode_GetGroupId(self));
    ip->type = htobe16(itype);
    ip->permissions = htobe16(iperms);

    ip->bmapType = kSFSBlockMap_Tree;
    ip->reserved[0] = 0;
    ip->reserved[1] = 0;
    ip->reserved[2] = 0;
    ip->bmap = self->bmap;
}

void SfsFile_ConvertOffset(SfsFileRef _Nonnull _Locked self, off_t offset, sfs_bno_t* _Nonnull pOutFba, ssize_t* _Nonnull pOutFbaOffset)
{
    SerenaFSRef fs = Inode_GetFilesystemAs(self, SerenaFS);

    *pOutFba = (sfs_bno_t)(offset >> (off_t)fs->blockShift);
    *pOutFbaOffset = (ssize_t)(offset & (off_t)fs->blockMask);
}

// Maps the disk block 'lba' if lba is > 0; otherwise allocates a new block.
// The new block is for read-only if read-only 'mode' is requested and it is
// suitable for writing back to disk if 'mode' is a replace/update mode.
// 'reservedLba' is a block that the caller has already allocated and that should
// be used as the new block. It is 0 if a new block should be allocated. The caller
// still owns the reserved block if this function fails.
static errno_t map_disk_block(SerenaFSRef _Nonnull fs, blkno_t lba, MapBlock mode, blkno_t reservedLba, sfs_bno_t* _Nonnull pOutOnDiskLba, SfsFileBlock* _Nonnull blk)
{
    decl_try_err();
    FSContainerRef fsContainer = Filesystem_GetContainer(fs);

    blk->b.token = 0;
    blk->b.data = NULL;
    blk->lba = lba;
    blk->wasAlloced = false;
    blk->isZeroFill = false;

    if (lba > 0) {
        // 'lba' comes from the disk. Don't follow it if it points outside the
        // volume or to the FS metadata
        if (SfsAllocator_IsDataLba(&fs->blockAllocator, lba)) {
            err = FSContainer_MapBlock(fsContainer, lba, mode, &blk->b);
        }
        else {
            err = EIO;
        }
    }
    else {
        if (mode == kMapBlock_ReadOnly) {
            blk->b.token = 0;
            blk->b.data = fs->emptyReadOnlyBlock;
            blk->isZeroFill = true;
            err = EOK;
        }
        else {
            blkno_t new_lba = reservedLba;

            if (new_lba == 0) {
                err = SfsAllocator_Allocate(&fs->blockAllocator, &new_lba);
            }
            if (err == EOK) {
                err = FSContainer_MapBlock(fsContainer, new_lba, kMapBlock_Cleared, &blk->b);
                
                if (err == EOK) {
                    blk->lba = new_lba;
                    blk->wasAlloced = true;
                    *pOutOnDiskLba = htobe32(new_lba);    
                }
                else if (reservedLba == 0) {
                    SfsAllocator_Deallocate(&fs->blockAllocator, new_lba);
                }
            }
        }
    }

    return err;
}

// Maps the file block 'fba' in the file 'self'. Note that this function
// allocates a new file block if 'mode' implies a write operation and the required
// file block doesn't exist yet. Missing indirect blocks on the way to the file
// block are allocated too. However this function does not commit the updated
// allocation bitmap back to disk. The caller has to trigger this. Marks the
// inode as modified if it allocated a block that is referenced by the inode
// itself.
// A read ('mode' == kMapBlock_ReadOnly) never allocates anything. A file block
// that doesn't exist or whose indirect blocks don't exist is returned as the
// zero-fill block.
// 'reservedLba' is used instead of a newly allocated block if it is not 0 and the
// file block doesn't exist yet. See map_disk_block().
static errno_t map_file_block(SfsFileRef _Nonnull _Locked self, sfs_bno_t fba, MapBlock mode, blkno_t reservedLba, SfsFileBlock* _Nonnull blk)
{
    decl_try_err();
    SerenaFSRef fs = Inode_GetFilesystemAs(self, SerenaFS);
    FSContainerRef fsContainer = Filesystem_GetContainer(fs);
    sfs_bmap_t* bmap = &self->bmap;

    if (fba < kSFSDirectBlockPointersCount) {
        blkno_t dat_lba = be32toh(bmap->direct[fba]);

        err = map_disk_block(fs, dat_lba, mode, reservedLba, &bmap->direct[fba], blk);
        if (err == EOK && blk->wasAlloced) {
            Inode_SetModified(self, kInodeFlag_StatusChanged);
        }
        return err;
    }


    // Find the indirect level that maps 'fba'. 'rfba' is the fba relative to
    // the first fba mapped by this level
    uint64_t rfba = (uint64_t)fba - kSFSDirectBlockPointersCount;
    int level = 0;

    while (level < kSFSIndirectBlockPointersCount && rfba >= fs->indirectCapacity[level]) {
        rfba -= fs->indirectCapacity[level];
        level++;
    }
    if (level >= kSFSIndirectBlockPointersCount) {
        return EFBIG;
    }


    // Walk down the tree. 'pp' points to the block pointer of the next block
    // in its (mapped) parent. Intermediate blocks are mapped read-only for a
    // read and for update otherwise. Allocating a block stores the new block
    // pointer in the parent and the parent is written back in this case. At
    // most two blocks are mapped at any time.
    const MapBlock ind_mode = (mode == kMapBlock_ReadOnly) ? kMapBlock_ReadOnly : kMapBlock_Update;
    sfs_bno_t* pp = &bmap->indirect[level];
    SfsFileBlock parent = {0};
    bool hasParent = false;

    for (int i = level; i >= 0; i--) {
        // Each entry of the current block maps 2^spanShift file blocks
        const uint32_t spanShift = (uint32_t)i * fs->indirectShift;
        const blkno_t lba = be32toh(*pp);
        SfsFileBlock ind;

        err = map_disk_block(fs, lba, ind_mode, 0, pp, &ind);
        if (hasParent) {
            if (!parent.isZeroFill) {
                // Write the parent back if it is new or if it got a new block
                // pointer. A new parent must be written even if mapping the
                // child failed since it is already referenced
                FSContainer_UnmapBlock(fsContainer, parent.b.token, (parent.wasAlloced || (err == EOK && ind.wasAlloced)) ? kWriteBlock_Deferred : kWriteBlock_None);
            }
            hasParent = false;
        }
        else if (err == EOK && ind.wasAlloced) {
            // New root indirect block. It's referenced by the inode
            Inode_SetModified(self, kInodeFlag_StatusChanged);
        }
        if (err != EOK) {
            return err;
        }

        const size_t idx = (size_t)(rfba >> spanShift);
        rfba -= ((uint64_t)idx) << spanShift;
        pp = &((sfs_bno_t*)ind.b.data)[idx];
        parent = ind;
        hasParent = true;
    }


    // 'parent' is the single indirect block now. Get the data block
    err = map_disk_block(fs, be32toh(*pp), mode, reservedLba, pp, blk);
    if (!parent.isZeroFill) {
        FSContainer_UnmapBlock(fsContainer, parent.b.token, (parent.wasAlloced || (err == EOK && blk->wasAlloced)) ? kWriteBlock_Deferred : kWriteBlock_None);
    }

    return err;
}

errno_t SfsFile_MapBlock(SfsFileRef _Nonnull _Locked self, sfs_bno_t fba, MapBlock mode, SfsFileBlock* _Nonnull blk)
{
    return map_file_block(self, fba, mode, 0, blk);
}

errno_t SfsFile_UnmapBlock(SfsFileRef _Nonnull _Locked self, SfsFileBlock* _Nonnull blk, WriteBlock mode)
{
    SerenaFSRef fs = Inode_GetFilesystemAs(self, SerenaFS);
    FSContainerRef fsContainer = Filesystem_GetContainer(fs);

    if (mode == kWriteBlock_None && blk->isZeroFill) {
        return EOK;
    }
    if (mode != kWriteBlock_None && blk->isZeroFill) {
        // The empty block is for reading only
        abort();
    }

    return FSContainer_UnmapBlock(fsContainer, blk->b.token, mode);
}

// Frees the blocks of the subtree that is rooted in the indirect block 'lba'
// at tree level 'level' (0: the entries point to data blocks; 1: the entries
// point to level 0 blocks; ...) that map a file block with a relative fba >=
// 'first'. The indirect block itself is freed too if 'first' is 0. Returns
// true if the indirect block was freed. The caller should then clear its
// pointer to the indirect block.
static bool trim_indirect(SerenaFSRef _Nonnull fs, blkno_t lba, int level, uint64_t first, bool* _Nonnull pDidTrim)
{
    FSContainerRef fsContainer = Filesystem_GetContainer(fs);
    const bool freeAll = (first == 0) ? true : false;
    FSBlock blk = {0};

    if (!SfsAllocator_IsDataLba(&fs->blockAllocator, lba)) {
        // Damaged block pointer. There's nothing we can free. Drop the pointer
        // if the whole subtree goes away
        if (freeAll) {
            *pDidTrim = true;
        }
        return freeAll;
    }

    // A block that we free completely is only read
    if (FSContainer_MapBlock(fsContainer, lba, (freeAll) ? kMapBlock_ReadOnly : kMapBlock_Update, &blk) != EOK) {
        return false;
    }

    sfs_bno_t* bp = (sfs_bno_t*)blk.data;
    const uint32_t spanShift = (uint32_t)level * fs->indirectShift;  // Each entry maps 2^spanShift file blocks
    const size_t firstIdx = (size_t)(first >> spanShift);
    bool isModified = false;

    for (size_t i = firstIdx; i < fs->indirectBlockEntryCount; i++) {
        const blkno_t child_lba = be32toh(bp[i]);

        if (child_lba == 0) {
            continue;
        }

        bool isChildFreed;
        if (level == 0) {
            SfsAllocator_Deallocate(&fs->blockAllocator, child_lba);
            *pDidTrim = true;
            isChildFreed = true;
        }
        else {
            const uint64_t childFirst = (i == firstIdx) ? first - (((uint64_t)firstIdx) << spanShift) : 0;
            isChildFreed = trim_indirect(fs, child_lba, level - 1, childFirst, pDidTrim);
        }

        if (isChildFreed && !freeAll) {
            bp[i] = 0;
            isModified = true;
        }
    }

    FSContainer_UnmapBlock(fsContainer, blk.token, (isModified) ? kWriteBlock_Deferred : kWriteBlock_None);

    if (freeAll) {
        SfsAllocator_Deallocate(&fs->blockAllocator, lba);
        *pDidTrim = true;
    }
    return freeAll;
}

// Trims (shortens) the size of the file to the new (and smaller) size 'newLength'.
// Note that this function may free blocks but it does not commit the changes to
// the allocation bitmap to the disk and doesn't set the inode modification flags.
// The caller has to do this. Note that this function always updates the file
// size even if no blocks are removed. It also always checks whether a block can
// be removed even if the file size of the node is already == newLength.
// Returns true if at least one block was actually trimmed; false otherwise
bool SfsFile_Trim(SfsFileRef _Nonnull _Locked self, off_t newLength)
{
    SerenaFSRef fs = Inode_GetFilesystemAs(self, SerenaFS);
    sfs_bmap_t* bmap = &self->bmap;
    bool didTrim = false;


    // Calculate the first fba to discard. Done in 64bit because the fba
    // following the last block of a max sized file doesn't fit in a sfs_bno_t
    const uint64_t first = ((uint64_t)newLength + fs->blockMask) >> fs->blockShift;


    // Trim the direct blocks
    for (uint64_t bn = first; bn < kSFSDirectBlockPointersCount; bn++) {
        if (bmap->direct[bn] > 0) {
            SfsAllocator_Deallocate(&fs->blockAllocator, be32toh(bmap->direct[bn]));
            bmap->direct[bn] = 0;
            didTrim = true;
        }
    }


    // Trim the indirect levels. 'base' is the first fba mapped by a level
    uint64_t base = kSFSDirectBlockPointersCount;

    for (int i = 0; i < kSFSIndirectBlockPointersCount; i++) {
        const uint64_t cap = fs->indirectCapacity[i];
        const blkno_t lba = be32toh(bmap->indirect[i]);

        if (lba > 0 && first < base + cap) {
            const uint64_t levelFirst = (first > base) ? first - base : 0;

            if (trim_indirect(fs, lba, i, levelFirst, &didTrim)) {
                bmap->indirect[i] = 0;
            }
        }
        base += cap;
    }

    Inode_SetFileSize(self, newLength);

    return didTrim;
}

// Note that this function does not commit the changes to the allocation bitmap to
// the disk and that it doesn't write the inode back. The caller has to do this.
errno_t SfsFile_AllocateContiguous(SfsFileRef _Nonnull _Locked self, off_t size)
{
    decl_try_err();
    SerenaFSRef fs = Inode_GetFilesystemAs(self, SerenaFS);
    const sfs_bmap_t* bmap = &self->bmap;
    blkno_t firstLba;

    if (size <= 0ll) {
        return EINVAL;
    }
    if (size > fs->maxFileSize) {
        return EFBIG;
    }

    for (int i = 0; i < kSFSDirectBlockPointersCount; i++) {
        if (bmap->direct[i] != 0) {
            return EINVAL;
        }
    }
    for (int i = 0; i < kSFSIndirectBlockPointersCount; i++) {
        if (bmap->indirect[i] != 0) {
            return EINVAL;
        }
    }

    const uint64_t count = ((uint64_t)size + fs->blockMask) >> fs->blockShift;
    if (count > (uint64_t)fs->blockAllocator.volumeBlockCount) {
        return ENOSPC;
    }


    // Allocate the data blocks first. So the indirect blocks can't end up between
    // them
    err = SfsAllocator_AllocateRun(&fs->blockAllocator, (blkcnt_t)count, &firstLba);
    if (err != EOK) {
        return err;
    }


    // Number of blocks of the run that are owned by the file
    blkcnt_t nOwned = 0;

    while (err == EOK && nOwned < (blkcnt_t)count) {
        SfsFileBlock blk;

        // A new block is always cleared
        err = map_file_block(self, (sfs_bno_t)nOwned, kMapBlock_Replace, firstLba + nOwned, &blk);
        if (err == EOK) {
            nOwned++;
            err = SfsFile_UnmapBlock(self, &blk, kWriteBlock_Deferred);
        }
    }

    if (err != EOK) {
        // Free every block exactly once. Someone else may already be using a block
        // that we've freed
        const off_t fileSize = Inode_GetFileSize(self);

        SfsFile_Trim(self, 0ll);
        Inode_SetFileSize(self, fileSize);

        for (blkcnt_t i = nOwned; i < (blkcnt_t)count; i++) {
            SfsAllocator_Deallocate(&fs->blockAllocator, firstLba + i);
        }
    }

    return err;
}

sfs_itype_t SfsITypeFromFileType(fs_ftype_t ftype)
{
    switch (ftype) {
        case FS_FTYPE_DIR:   return kSFSInode_Directory;
        case FS_FTYPE_REG:   return kSFSInode_RegularFile;
        default:        return 0;
    }
}

fs_ftype_t SfsFileTypeFromIType(sfs_itype_t itype)
{
    switch (itype) {
        case kSFSInode_Directory:   return FS_FTYPE_DIR;
        case kSFSInode_RegularFile: return FS_FTYPE_REG;
        default:                    abort();
    }
}


class_func_defs(SfsFile, Inode,
);
