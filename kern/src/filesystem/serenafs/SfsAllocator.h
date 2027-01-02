// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef SfsAllocator_h
#define SfsAllocator_h

#include <kern/errno.h>
#include <kobj/Any.h>
#include <kpi/sefs_format.h>
#include <kpi/types.h>
#include <sched/mtx.h>


typedef struct SfsAllocator {
    mtx_t                   mtx;                    // Protects all block allocation related state

    uint8_t* _Nullable      bitmap;
    size_t                  bitmapByteSize;
    blkno_t                 bitmapLba;              // Info for writing the allocation bitmap back to disk
    blkcnt_t                bitmapBlockCount;       // -"-

    uint8_t* _Nullable      dirtyBitmapBlocks;      // Each bit represents a block of the bitmap that has changed and needs to be committed to disk

    size_t                  blockSize;              // Disk block size in bytes
    uint32_t                volumeBlockCount;
} SfsAllocator;


extern void SfsAllocator_Init(SfsAllocator* _Nonnull self);
extern void SfsAllocator_Deinit(SfsAllocator* _Nonnull self);

extern errno_t SfsAllocator_Start(SfsAllocator* _Nonnull self, FSContainerRef _Nonnull fsContainer, const sfs_vol_header_t* _Nonnull vhp, size_t blockSize);
extern void SfsAllocator_Stop(SfsAllocator* _Nonnull self);
extern void AllocationBitmap_SetBlockInUse(uint8_t *bitmap, blkno_t lba, bool inUse);

// Returns true if 'lba' is the address of a block that may store inode or file
// data. This means that the block lies inside the volume and that it is neither
// the volume header nor a block of the allocation bitmap. Use this function to
// validate block addresses that were read from the disk.
extern bool SfsAllocator_IsDataLba(SfsAllocator* _Nonnull self, blkno_t lba);

extern errno_t SfsAllocator_Allocate(SfsAllocator* _Nonnull self, blkno_t* _Nonnull pOutLba);

// Allocates 'count' blocks that are next to each other and returns the address of
// the first one. Fails with ENOSPC and allocates nothing if there's no big enough
// run of free blocks.
extern errno_t SfsAllocator_AllocateRun(SfsAllocator* _Nonnull self, blkcnt_t count, blkno_t* _Nonnull pOutLba);

extern void SfsAllocator_Deallocate(SfsAllocator* _Nonnull self, blkno_t lba);

extern errno_t SfsAllocator_CommitToDisk(SfsAllocator* _Nonnull self, FSContainerRef _Nonnull fsContainer);

extern blkcnt_t SfsAllocator_GetAllocatedBlockCount(SfsAllocator* _Nonnull self);

#endif /* SfsAllocator_h */
