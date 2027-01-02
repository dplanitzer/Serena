// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "sefs_init.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/bit.h>
#include <ext/endian.h>
#include <ext/math.h>
#include <kpi/sefs_format.h>


// Sets the in-use bit corresponding to the logical block address 'lba' as in-use or not
// (same as AllocationBitmap_SetInUse())
static void alloc_bmp_mark_used(uint8_t *bitmap, blkno_t lba, bool inUse)
{
    uint8_t* bytePtr = &bitmap[lba >> 3];
    const uint8_t bitNo = 7 - (lba & 0x07);

    if (inUse) {
        *bytePtr |= (1 << bitNo);
    }
    else {
        *bytePtr &= ~(1 << bitNo);
    }
}

int sefs_init(intptr_t fd, sefs_block_write_t _Nonnull block_write, blkcnt_t blockCount, size_t blockSize, const nanotime_t* creatTime, uid_t uid, gid_t gid, fs_perms_t permissions, const char* _Nonnull label)
{
    int r = -1;

    // Make sure that the disk is compatible with our FS
    if (!ispow2_sz(blockSize)) {
        errno = EINVAL;
        return -1;
    }
    if (blockSize < kSFSVolume_MinBlockSize) {
        errno = EINVAL;
        return -1;
    }
    if (blockCount < kSFSVolume_MinBlockCount) {
        errno = ENOSPC;
        return -1;
    }
    if (strlen(label) > kSFSMaxVolumeLabelLength) {
        errno = ERANGE;
        return -1;
    }
    if (blockCount > UINT32_MAX) {
        // The volume header stores the block count in 32 bits
        errno = EFBIG;
        return -1;
    }


    void* bp = malloc(blockSize);
    if (bp == NULL) {
        errno = ENOMEM;
        return -1;
    }


    // Structure of the initialized FS:
    // LBA  
    // 0        Boot Area Block #0
    // 1        Boot Area Block #1
    // 2        Volume Header Block
    // 3        Allocation Bitmap Block #0
    // .        ...
    // Nab+2    Allocation Bitmap Block #Nab-1
    // Nab+3    Root Directory Inode
    // Nab+4    Root Directory Contents Block #0
    // Nab+5    Unused
    // .        ...
    // Figure out the size and location of the allocation bitmap and root directory
    const uint32_t allocationBitmapByteSize = (blockCount + 7) >> 3;
    const blkcnt_t allocBitmapBlockCount = (allocationBitmapByteSize + (blockSize - 1)) / blockSize;
    const blkno_t allocBitmapLba = kSFSVolume_HeaderBno + 1;
    const blkno_t rootDirLba = allocBitmapLba + allocBitmapBlockCount;
    const blkno_t rootDirContLba = rootDirLba + 1;


    // Clear the boot area. This makes sure that a boot block that is still on the
    // disk from an earlier use does not survive
    memset(bp, 0, blockSize);
    for (blkno_t i = 0; i < kSFSVolume_BootAreaBlockCount; i++) {
        if (block_write(fd, bp, kSFSVolume_BootAreaBno + i, blockSize) != 0) {
            goto catch;
        }
    }


    // Write the volume header
    sfs_vol_header_t* vhp = (sfs_vol_header_t*)bp;
    memset(bp, 0, blockSize);
    vhp->signature = htobe32(kSFSSignature_SerenaFS);
    vhp->version = htobe32(kSFSVersion_Current);
    vhp->attributes = htobe32(0);
    vhp->creationTime.tv_sec = htobe32(creatTime->tv_sec);
    vhp->creationTime.tv_nsec = htobe32(creatTime->tv_nsec);
    vhp->modificationTime.tv_sec = htobe32(creatTime->tv_sec);
    vhp->modificationTime.tv_nsec = htobe32(creatTime->tv_nsec);
    vhp->volBlockSize = htobe32(blockSize);
    vhp->volBlockCount = htobe32(blockCount);
    vhp->allocBitmapByteSize = htobe32(allocationBitmapByteSize);
    vhp->lbaRootDir = htobe32(rootDirLba);
    vhp->lbaAllocBitmap = htobe32(allocBitmapLba);
    vhp->labelLength = strlen(label);
    memcpy(vhp->label, label, vhp->labelLength);
    vhp->dirType = kSFSDirectory_Distributed;
    // XXX store a nil UUID until we're able to generate a unique id
    memset(vhp->volumeId, 0, kSFSVolumeIdLength);
    if (block_write(fd, bp, kSFSVolume_HeaderBno, blockSize) != 0) {
        goto catch;
    }


    // Write the allocation bitmap
    // Note that we mark the blocks that we already know are in use as in-use.
    // The bits past the end of the volume in the last bitmap block stay clear;
    // the SerenaFS allocator never looks beyond 'volBlockCount'.
    const size_t nAllocationBitsPerBlock = blockSize << 3;
    const blkno_t nBlocksToAllocate = rootDirContLba + 1; // boot area + volume header + alloc bitmap + root dir inode + root dir content
    blkno_t nBlocksAllocated = 0;

    for (blkno_t i = 0; i < allocBitmapBlockCount; i++) {
        uint8_t* bbp = bp;
        blkno_t bitNo = 0;

        memset(bbp, 0, blockSize);
        while (nBlocksAllocated < nBlocksToAllocate && bitNo < nAllocationBitsPerBlock) {
            alloc_bmp_mark_used(bbp, bitNo, true);
            nBlocksAllocated++;
            bitNo++;
        }

        if (block_write(fd, bp, allocBitmapLba + i, blockSize) != 0) {
            goto catch;
        }
    }


    // Write the root directory inode
    sfs_inode_t* ip = (sfs_inode_t*)bp;
    memset(ip, 0, blockSize);
    ip->size = htobe64(2 * sizeof(sfs_dirent_t));
    ip->accessTime.tv_sec = htobe32(creatTime->tv_sec);
    ip->accessTime.tv_nsec = htobe32(creatTime->tv_nsec);
    ip->modificationTime.tv_sec = htobe32(creatTime->tv_sec);
    ip->modificationTime.tv_nsec = htobe32(creatTime->tv_nsec);
    ip->statusChangeTime.tv_sec = htobe32(creatTime->tv_sec);
    ip->statusChangeTime.tv_nsec = htobe32(creatTime->tv_nsec);
    ip->signature = htobe32(kSFSSignature_Inode);
    ip->id = htobe32(rootDirLba);
    ip->pnid = htobe32(rootDirLba);
    ip->linkCount = htobe32(1);
    ip->uid = htobe32(uid);
    ip->gid = htobe32(gid);
    ip->type = htobe16(kSFSInode_Directory);
    ip->permissions = htobe16(permissions & 0777);
    ip->bmapType = kSFSBlockMap_Tree;
    ip->bmap.direct[0] = htobe32(rootDirContLba);
    if (block_write(fd, bp, rootDirLba, blockSize) != 0) {
        goto catch;
    }


    // Write the root directory content. This is just the entries '.' and '..'
    // which both point back to the root directory.
    sfs_dirent_t* dep = (sfs_dirent_t*)bp;
    memset(dep, 0, blockSize);
    dep[0].id = htobe32(rootDirLba);
    dep[0].len = 1;
    dep[0].filename[0] = '.';
    dep[1].id = htobe32(rootDirLba);
    dep[1].len = 2;
    dep[1].filename[0] = '.';
    dep[1].filename[1] = '.';
    if (block_write(fd, bp, rootDirContLba, blockSize) != 0) {
        goto catch;
    }
    r = 0;

catch:
    if (r != 0) {
        // Make sure that free() doesn't change the error
        const int saved_err = errno;

        free(bp);
        errno = saved_err;
    }
    else {
        free(bp);
    }
    return r;
}
