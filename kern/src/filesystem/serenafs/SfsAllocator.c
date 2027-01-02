// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "SfsAllocator.h"
#include <string.h>
#include <ext/endian.h>
#include <ext/math.h>
#include <filesystem/FSContainer.h>
#include <filesystem/FSUtilities.h>
#include <kpi/nanotime.h>


void SfsAllocator_Init(SfsAllocator* _Nonnull self)
{
    memset(self, 0, sizeof(SfsAllocator));
    mtx_init(&self->mtx);
}

void SfsAllocator_Deinit(SfsAllocator* _Nonnull self)
{
    SfsAllocator_Stop(self);
    mtx_deinit(&self->mtx);
}

errno_t SfsAllocator_Start(SfsAllocator* _Nonnull self, FSContainerRef _Nonnull fsContainer, const sfs_vol_header_t* _Nonnull vhp, size_t blockSize)
{
    decl_try_err();
    const uint32_t volumeBlockCount = be32toh(vhp->volBlockCount);
    const uint32_t allocationBitmapByteSize = be32toh(vhp->allocBitmapByteSize);
    const blkno_t allocationBitmapLba = be32toh(vhp->lbaAllocBitmap);
    FSBlock blk = {0};

    // Validate the volume geometry. The volume must fit on the disk, the bitmap
    // must cover exactly the blocks of the volume and it must be stored inside
    // the volume, behind the volume header.
    if (volumeBlockCount < kSFSVolume_MinBlockCount || volumeBlockCount > FSContainer_GetBlockCount(fsContainer)) {
        return ENOFS;
    }
    if (allocationBitmapByteSize != (volumeBlockCount >> 3) + (((volumeBlockCount & 0x07) != 0) ? 1 : 0)) {
        return ENOFS;
    }

    const blkcnt_t allocationBitmapBlockCount = allocationBitmapByteSize / blockSize + (((allocationBitmapByteSize % blockSize) != 0) ? 1 : 0);
    if (allocationBitmapLba <= kSFSVolume_HeaderBno || allocationBitmapLba >= volumeBlockCount || allocationBitmapBlockCount > volumeBlockCount - allocationBitmapLba) {
        return ENOFS;
    }

    size_t allocBitmapByteSize = allocationBitmapByteSize;
    self->bitmapLba = allocationBitmapLba;
    self->bitmapBlockCount = allocationBitmapBlockCount;
    self->bitmapByteSize = allocBitmapByteSize;
    self->blockSize = blockSize;
    self->volumeBlockCount = volumeBlockCount;

    try(FSAllocateCleared((self->bitmapBlockCount + 7) >> 3, (void**)&self->dirtyBitmapBlocks));
    try(FSAllocate(allocBitmapByteSize, (void**)&self->bitmap));
    uint8_t* pAllocBitmap = self->bitmap;


    for (blkno_t lba = 0; lba < self->bitmapBlockCount; lba++) {
        const size_t nBytesToCopy = __min(blockSize, allocBitmapByteSize);

        try(FSContainer_MapBlock(fsContainer, self->bitmapLba + lba, kMapBlock_ReadOnly, &blk));
        memcpy(pAllocBitmap, blk.data, nBytesToCopy);
        FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_None);
        blk.token = 0;
        blk.data = NULL;

        allocBitmapByteSize -= nBytesToCopy;
        pAllocBitmap += blockSize;
    }

catch:
    if (err != EOK) {
        SfsAllocator_Stop(self);
    }
    return err;
}

void SfsAllocator_Stop(SfsAllocator* _Nonnull self)
{
    FSDeallocate(self->dirtyBitmapBlocks);
    self->dirtyBitmapBlocks = NULL;

    FSDeallocate(self->bitmap);
    self->bitmap = NULL;

    self->bitmapBlockCount = 0;
    self->bitmapByteSize = 0;
    self->bitmapLba = 0;
    self->volumeBlockCount = 0;
}

// Returns true if the allocation block 'lba' is in use and false otherwise
static bool AllocationBitmap_IsBlockInUse(const uint8_t *bitmap, blkno_t lba)
{
    return ((bitmap[lba >> 3] & (1 << (7 - (lba & 0x07)))) != 0) ? true : false;
}

// Sets the in-use bit corresponding to the logical block address 'lba' as in-use or not
void AllocationBitmap_SetBlockInUse(uint8_t *bitmap, blkno_t lba, bool inUse)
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

// Returns true if 'lba' is the address of a block that may store inode or file
// data. This is not the case for the boot area, the volume header and the
// allocation bitmap. Note that the volume geometry doesn't change while the FS is
// mounted and thus this function doesn't need to take the allocator lock.
bool SfsAllocator_IsDataLba(SfsAllocator* _Nonnull self, blkno_t lba)
{
    if (lba <= kSFSVolume_HeaderBno || lba >= self->volumeBlockCount) {
        return false;
    }
    if (lba >= self->bitmapLba && lba - self->bitmapLba < self->bitmapBlockCount) {
        return false;
    }

    return true;
}

errno_t SfsAllocator_Allocate(SfsAllocator* _Nonnull self, blkno_t* _Nonnull pOutLba)
{
    decl_try_err();
    blkno_t lba = 0;    // Safe because LBA #0 belongs to the boot area and is never handed out

    mtx_lock(&self->mtx);

    // Never hand out the boot area, the volume header or a block of the allocation
    // bitmap, even if a damaged bitmap marks them as free
    for (blkno_t i = kSFSVolume_HeaderBno + 1; i < self->volumeBlockCount; i++) {
        if (!AllocationBitmap_IsBlockInUse(self->bitmap, i) && SfsAllocator_IsDataLba(self, i)) {
            lba = i;
            break;
        }
    }
    if (lba == 0) {
        throw(ENOSPC);
    }

    AllocationBitmap_SetBlockInUse(self->bitmap, lba, true);
    AllocationBitmap_SetBlockInUse(self->dirtyBitmapBlocks, (lba >> 3) / self->blockSize, true);
    mtx_unlock(&self->mtx);

    *pOutLba = lba;
    return EOK;

catch:
    if (lba > 0) {
        AllocationBitmap_SetBlockInUse(self->bitmap, lba, false);
    }
    mtx_unlock(&self->mtx);
    *pOutLba = 0;

    return err;
}

errno_t SfsAllocator_AllocateRun(SfsAllocator* _Nonnull self, blkcnt_t count, blkno_t* _Nonnull pOutLba)
{
    blkno_t first = 0;
    blkcnt_t n = 0;

    *pOutLba = 0;
    if (count == 0) {
        return EINVAL;
    }

    mtx_lock(&self->mtx);

    // Find the first run that is big enough. See SfsAllocator_Allocate() about
    // the use of SfsAllocator_IsDataLba()
    for (blkno_t i = kSFSVolume_HeaderBno + 1; i < self->volumeBlockCount && n < count; i++) {
        if (!AllocationBitmap_IsBlockInUse(self->bitmap, i) && SfsAllocator_IsDataLba(self, i)) {
            if (n == 0) {
                first = i;
            }
            n++;
        }
        else {
            n = 0;
        }
    }

    if (n == count) {
        for (blkno_t i = first; i < first + count; i++) {
            AllocationBitmap_SetBlockInUse(self->bitmap, i, true);
            AllocationBitmap_SetBlockInUse(self->dirtyBitmapBlocks, (i >> 3) / self->blockSize, true);
        }
    }

    mtx_unlock(&self->mtx);

    if (n < count) {
        return ENOSPC;
    }

    *pOutLba = first;
    return EOK;
}

void SfsAllocator_Deallocate(SfsAllocator* _Nonnull self, blkno_t lba)
{
    // Ignore 0 (no block) and block addresses from a damaged inode or indirect
    // block that point outside the volume or to the FS metadata
    if (!SfsAllocator_IsDataLba(self, lba)) {
        return;
    }

    mtx_lock(&self->mtx);
    AllocationBitmap_SetBlockInUse(self->bitmap, lba, false);
    AllocationBitmap_SetBlockInUse(self->dirtyBitmapBlocks, (lba >> 3) / self->blockSize, true);
    mtx_unlock(&self->mtx);
}

blkcnt_t SfsAllocator_GetAllocatedBlockCount(SfsAllocator* _Nonnull self)
{
    blkcnt_t count = 0;

    mtx_lock(&self->mtx);

    for (blkno_t i = 0; i < self->volumeBlockCount; i++) {
        if (AllocationBitmap_IsBlockInUse(self->bitmap, i)) {
            count++;
        }
    }

    mtx_unlock(&self->mtx);

    return count;
}

errno_t SfsAllocator_CommitToDisk(SfsAllocator* _Nonnull self, FSContainerRef _Nonnull fsContainer)
{
    decl_try_err();
    FSBlock blk = {0};

    mtx_lock(&self->mtx);

    for (blkno_t i = 0; i < self->bitmapBlockCount; i++) {
        if (AllocationBitmap_IsBlockInUse(self->dirtyBitmapBlocks, i)) {
            const blkno_t allocationBitmapBlockLba = self->bitmapLba + i;
            const size_t byteOffset = (size_t)i * self->blockSize;
            const uint8_t* pBitmapData = &self->bitmap[byteOffset];
            const size_t nBytesToCopy = __min(self->blockSize, self->bitmapByteSize - byteOffset);

            // The last bitmap block may only be partially covered by the bitmap.
            // Its remaining bytes are cleared by the mapping
            if ((err = FSContainer_MapBlock(fsContainer, allocationBitmapBlockLba, kMapBlock_Cleared, &blk)) == EOK) {
                memcpy(blk.data, pBitmapData, nBytesToCopy);
                FSContainer_UnmapBlock(fsContainer, blk.token, kWriteBlock_Deferred);
            }
            
            blk.token = 0;
            blk.data = NULL;

            if (err != EOK) {
                break;
            }

            AllocationBitmap_SetBlockInUse(self->dirtyBitmapBlocks, i, false);
        }
    }

    mtx_unlock(&self->mtx);

    return err;
}
