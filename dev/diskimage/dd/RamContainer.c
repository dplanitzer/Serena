//
//  RamContainer.c
//  diskimage
//
//  Created by Dietmar Planitzer on 10/12/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "RamContainer.h"
#include "diskimage.h"
#include <errno.h>
#include <ext/bit.h>
#include <ext/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/endian.h>
#include <ext/math.h>
#include <kpi/disk.h>
#include <kpi/smg.h>


/**
 * Translates DDO_XXX flags into a static fopen() mode string.
 * @param flags Bitwise OR of DDO_RDONLY, DDO_WRONLY, DDO_RDWR, DDO_CREAT, DDO_TRUNC, DDO_EXCL.
 * @return      Pointer to a static mode string, or NULL if no fopen() equivalent exists.
 */
static const char *flags_to_fopen_mode(int flags) {
    int accmode = flags & DDO_ACCMODE;
    int creat   = (flags & DDO_CREAT) != 0;
    int trunc   = (flags & DDO_TRUNC) != 0;
    int excl    = (flags & DDO_EXCL)  != 0;

    // DDO_EXCL without DDO_CREAT is invalid for fopen()
    if (excl && !creat) {
        errno = EINVAL;
        return NULL;
    }

    if (accmode == DDO_RDONLY) {
        if (!creat && !trunc) {
            return "rb";
        }
    } else if (accmode == DDO_WRONLY) {
        if (creat && trunc) {
            return excl ? "wbx" : "wb";
        }
    } else if (accmode == DDO_RDWR) {
        if (!creat && !trunc) {
            return "r+b";
        } else if (creat && trunc) {
            return excl ? "w+bx" : "w+b";
        }
    }

    errno = EINVAL;
    return NULL;
}


static errno_t _RamContainer_Create(const dd_disk_params_t* _Nonnull format, RamContainerRef _Nullable * _Nonnull pOutSelf)
{
    RamContainerRef self;

    const errno_t err = FSContainer_Create(class(RamContainer), format->blocksPerDisk, format->blockSize, 0, (FSContainerRef*)&self);
    if (err != EOK) {
        return err;
    }

    self->diskImage = malloc(format->blocksPerDisk * format->blockSize);
    self->mappedFlags = calloc(format->blocksPerDisk, sizeof(uint8_t));
    if (self->diskImage == NULL || self->mappedFlags == NULL) {
        Object_Release(self);
        return ENOMEM;
    }

    self->blockShift = log2_sz(format->blockSize);
    self->blockMask = format->blockSize - 1;
    self->lowestWrittenToLba = ~0;
    self->highestWrittenToLba = 0;
    self->format = format->format;

    *pOutSelf = self;
    return EOK;
}

errno_t RamContainer_Open(const char* _Nonnull path, int flags, const dd_disk_params_t* _Nullable params, RamContainerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    RamContainerRef self;
    dd_disk_params_t dif;
    dd_disk_info_t info;
    const bool isCreate = ((flags & DDO_CREAT) == DDO_CREAT) ? true : false;

    if (!isCreate) {
        err = di_describe_diskimage(path, &info);
        if (err != EOK) {
            return err;
        }

        dif.name = "";
        dif.blockSize = info.bytesPerSector;
        dif.blocksPerDisk = info.sectorsPerTrack * info.headsPerCylinder * info.cylindersPerDisk;
        dif.format = info.format;
    }
    else {
        if (params == NULL) {
            return EINVAL;
        }
        
        dif = *params;
    }

    err = _RamContainer_Create(&dif, &self);
    if (err != EOK) {
        return err;
    }


    const char* mode = flags_to_fopen_mode(flags);
    if (mode == NULL) {
        Object_Release(self);
        return errno;
    }

    self->fp = fopen(path, mode);
    if (self->fp == NULL) {
        Object_Release(self);
        return errno;
    }


    if (!isCreate) {
        if (fread(self->diskImage, dif.blockSize, dif.blocksPerDisk, self->fp) != dif.blocksPerDisk) {
            Object_Release(self);
            return EIO;
        }
        rewind(self->fp);
    }
    else {
        self->isDirty = true;
    }


    *pOutSelf = self;
    return EOK;
}

void RamContainer_deinit(RamContainerRef _Nonnull self)
{
    if (self->fp) {
        fclose(self->fp);
        self->fp = NULL;
    }

    free(self->mappedFlags);
    self->mappedFlags = NULL;

    free(self->diskImage);
    self->diskImage = NULL;
}

errno_t RamContainer_mapBlock(struct RamContainer* _Nonnull self, blkno_t lba, MapBlock mode, FSBlock* _Nonnull blk)
{
    decl_try_err();

    if (self->mappedFlags[lba]) {
        abort();
        //XXX for now. Should really wait until the block has been unmapped
    }

    switch (mode) {
        case kMapBlock_ReadOnly:
        case kMapBlock_Update:
        case kMapBlock_Replace:
        case kMapBlock_Cleared:
            if (lba < FSContainer_GetBlockCount(self)) {
                blk->token = lba + 1;
                blk->data = &self->diskImage[lba << self->blockShift];
            }
            else {
                err = ENXIO;
            }
            break;

        default:
            abort();
            break;
    }

    if (err == EOK) {
        if (mode == kMapBlock_Cleared) {
            memset(blk->data, 0, FSContainer_GetBlockSize(self));
        }

        self->mappedFlags[lba] = true;
    }

    return err;
}

// Writes the contents of 'buf' to the block at index 'lba'. 'buf'
// must be big enough to hold a full block. Blocks the caller until the
// write has completed. The contents of the block on disk is left in an
// indeterminate state of the write fails in the middle of the write. The
// block may contain a mix of old and new data.
errno_t RamContainer_unmapBlock(struct RamContainer* _Nonnull self, intptr_t token, WriteBlock mode)
{
    decl_try_err();

    if (token == 0) {
        return EOK;
    }

    blkno_t lba = token - 1;
    switch (mode) {
        case kWriteBlock_None:
            self->mappedFlags[lba] = false;
            break;

        case kWriteBlock_Sync:
        case kWriteBlock_Deferred:
            if (lba < FSContainer_GetBlockCount(self)) {
                if (lba < self->lowestWrittenToLba) {
                    self->lowestWrittenToLba = lba;
                }
                if (lba > self->highestWrittenToLba) {
                    self->highestWrittenToLba = lba;
                }

                self->isDirty = true;
                self->mappedFlags[lba] = false;
            }
            else {
                err = ENXIO;
            }
            break;

        default:
            abort();
            break;
    }

    return err;
}

static void convert_offset(struct RamContainer* _Nonnull self, off_t offset, blkno_t* _Nonnull pOutBlockIdx, ssize_t* _Nonnull pOutBlockOffset)
{
    *pOutBlockIdx = (blkno_t)(offset >> (off_t)self->blockShift);
    *pOutBlockOffset = (ssize_t)(offset & (off_t)self->blockMask);
}

errno_t RamContainer_Read(RamContainerRef _Nonnull self, void* _Nonnull buf, ssize_t nBytesToRead, off_t offset, ssize_t* _Nonnull pOutBytesRead)
{
    decl_try_err();
    const off_t diskSize = (off_t)FSContainer_GetBlockCount(self) << (off_t)self->blockShift;
    uint8_t* dp = buf;
    ssize_t nBytesRead = 0;

    if (nBytesToRead < 0) {
        throw(EINVAL);
    }
    if (nBytesToRead > 0) {
        if (offset < 0ll) {
            throw(EOVERFLOW);
        }
        if (offset >= diskSize) {
            throw(ENXIO);
        }
    }


    // Limit 'nBytesToRead' to the range of bytes that is actually available
    // starting at 'offset'.
    const off_t nAvailBytes = diskSize - offset;

    if (nAvailBytes > 0) {
        if (nAvailBytes <= (off_t)SSIZE_MAX && (ssize_t)nAvailBytes < nBytesToRead) {
            nBytesToRead = (ssize_t)nAvailBytes;
        }
        // Otherwise, use 'nBytesToRead' as is
    } else {
        nBytesToRead = 0;
    }


    // Get the block index and block offset that corresponds to 'offset'. We start
    // iterating through blocks there.
    blkno_t blockIdx;
    ssize_t blockOffset;
    convert_offset(self, offset, &blockIdx, &blockOffset);


    // Iterate through a contiguous sequence of blocks until we've read all
    // required bytes.
    while (nBytesToRead > 0) {
        const ssize_t nRemainderBlockSize = (ssize_t)FSContainer_GetBlockSize(self) - blockOffset;
        const ssize_t nBytesToReadInBlock = (nBytesToRead > nRemainderBlockSize) ? nRemainderBlockSize : nBytesToRead;
        FSBlock blk = {0};

        errno_t e1 = FSContainer_MapBlock(self, blockIdx, kMapBlock_ReadOnly, &blk);
        if (e1 != EOK) {
            err = (nBytesRead == 0) ? e1 : EOK;
            break;
        }
        
        memcpy(dp, blk.data + blockOffset, nBytesToReadInBlock);
        FSContainer_UnmapBlock(self, blk.token, kWriteBlock_None);

        nBytesToRead -= nBytesToReadInBlock;
        nBytesRead += nBytesToReadInBlock;
        dp += nBytesToReadInBlock;

        blockOffset = 0;
        blockIdx++;
    }


catch:
    *pOutBytesRead = nBytesRead;
    return err;
}

errno_t RamContainer_Write(RamContainerRef _Nonnull self, const void* _Nonnull buf, ssize_t nBytesToWrite, off_t offset, ssize_t* _Nonnull pOutBytesWritten)
{
    decl_try_err();
    const off_t diskSize = (off_t)FSContainer_GetBlockCount(self) << (off_t)self->blockShift;
    const uint8_t* sp = buf;
    ssize_t nBytesWritten = 0;

    if (nBytesToWrite < 0) {
        throw(EINVAL);
    }
    if (nBytesToWrite > 0) {
        if (offset < 0ll) {
            throw(EOVERFLOW);
        }
        if (offset >= diskSize) {
            throw(ENXIO);
        }
    }


    // Limit 'nBytesToWrite' to the range of bytes that is actually available
    // starting at 'offset'.
    const off_t nAvailBytes = diskSize - offset;

    if (nAvailBytes > 0) {
        if (nAvailBytes <= (off_t)SSIZE_MAX && (ssize_t)nAvailBytes < nBytesToWrite) {
            nBytesToWrite = (ssize_t)nAvailBytes;
        }
        // Otherwise, use 'nBytesToWrite' as is
    } else {
        nBytesToWrite = 0;
    }


    // Get the block index and block offset that corresponds to 'offset'. We start
    // iterating through blocks there.
    blkno_t blockIdx;
    ssize_t blockOffset;
    convert_offset(self, offset, &blockIdx, &blockOffset);


    // Iterate through a contiguous sequence of blocks until we've written all
    // required bytes.
    while (nBytesToWrite > 0) {
        const ssize_t nRemainderBlockSize = (ssize_t)FSContainer_GetBlockSize(self) - blockOffset;
        const ssize_t nBytesToWriteInBlock = (nBytesToWrite > nRemainderBlockSize) ? nRemainderBlockSize : nBytesToWrite;
        MapBlock mmode = (nBytesToWriteInBlock == (ssize_t)FSContainer_GetBlockSize(self)) ? kMapBlock_Replace : kMapBlock_Update;
        FSBlock blk = {0};

        errno_t e1 = FSContainer_MapBlock(self, blockIdx, mmode, &blk);
        if (e1 == EOK) {
            memcpy(blk.data + blockOffset, sp, nBytesToWriteInBlock);
            e1 = FSContainer_UnmapBlock(self, blk.token, kWriteBlock_Sync);
        }
        if (e1 != EOK) {
            err = (nBytesWritten == 0) ? e1 : EOK;
            break;
        }

        nBytesToWrite -= nBytesToWriteInBlock;
        nBytesWritten += nBytesToWriteInBlock;
        sp += nBytesToWriteInBlock;

        blockOffset = 0;
        blockIdx++;
    }


catch:
    *pOutBytesWritten = nBytesWritten;
    return err;
}

void RamContainer_WipeDisk(RamContainerRef _Nonnull self)
{
    const blkcnt_t blockCount = FSContainer_GetBlockCount(self);

    memset(self->diskImage, 0, blockCount << self->blockShift);
    
    self->lowestWrittenToLba = 0;
    self->highestWrittenToLba = blockCount - 1;
    self->isDirty = true;
}

errno_t RamContainer_Sync(RamContainerRef _Nonnull self)
{
    const blkcnt_t blockCount = FSContainer_GetBlockCount(self);
    const size_t blockSize = FSContainer_GetBlockSize(self);

    if (!self->isDirty) {
        return EOK;
    }

    rewind(self->fp);
    errno = 0;

    if (self->format == DD_FORMAT_SERENA) {
        SMG_Header  hdr;

        memset(&hdr, 0, sizeof(SMG_Header));
        hdr.signature = htobe32(SMG_SIGNATURE);
        hdr.headerSize = htobe32(SMG_HEADER_SIZE);
        hdr.physicalBlockCount = htobe64(blockCount);
        hdr.logicalBlockCount = htobe64((uint64_t)self->highestWrittenToLba + 1ull);
        hdr.blockSize = htobe32(blockSize);
        hdr.options = 0;

        fwrite(&hdr, SMG_HEADER_SIZE, 1, self->fp);
        if (ferror(self->fp)) {
            return errno;
        }
    }

    blkcnt_t nBlocksToWrite = blockCount;
    if (self->format == DD_FORMAT_SERENA) {
        nBlocksToWrite = __min(nBlocksToWrite, self->highestWrittenToLba + 1);
    }

    fwrite(self->diskImage, blockSize, nBlocksToWrite, self->fp);
    fflush(self->fp);
    if (ferror(self->fp)) {
        return errno;
    }

    self->isDirty = false;

    return EOK;
}


class_func_defs(RamContainer, FSContainer,
override_func_def(deinit, RamContainer, Object)
override_func_def(mapBlock, RamContainer, FSContainer)
override_func_def(unmapBlock, RamContainer, FSContainer)
);
