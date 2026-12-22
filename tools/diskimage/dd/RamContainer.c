// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "RamContainer.h"
#include "diskimage.h"
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <ext/bit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/endian.h>
#include <ext/math.h>
#include <kpi/disk.h>
#include <kpi/smg.h>
#include <machine/amiga/adf.h>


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


#define ADF_DD_BLOCK_COUNT  (ADF_CYLS_PER_DISK * ADF_HEADS_PER_CYL * ADF_DD_SECS_PER_TRACK)
#define ADF_HD_BLOCK_COUNT  (ADF_CYLS_PER_DISK * ADF_HEADS_PER_CYL * ADF_HD_SECS_PER_TRACK)
#define ADF_DD_FILE_SIZE    ((size_t)ADF_DD_BLOCK_COUNT * ADF_SECTOR_DATA_SIZE)
#define ADF_HD_FILE_SIZE    ((size_t)ADF_HD_BLOCK_COUNT * ADF_SECTOR_DATA_SIZE)

// Smallest block size of a Serena disk image that we accept
#define SMG_MIN_BLOCK_SIZE  512


// The layout of an existing disk image file
typedef struct disk_layout {
    dd_disk_params_t    params;
    long                dataOffset;         // Offset of the first stored block in the file
    blkcnt_t            storedBlockCount;   // Number of blocks stored in the file
    uint32_t            options;            // SMG_OPTION_XXX
} disk_layout_t;


// Returns the errno of a failed stdio call or EIO if the call didn't set it
static errno_t io_error(void)
{
    return (errno != 0) ? errno : EIO;
}

// Determines the format and layout of the disk image file 'fp' without relying
// on ftell() (which is limited to 'long' and thus 2GB on some hosts). A Serena
// disk image is identified by its header and an ADF by its exact file size.
static errno_t parse_disk_layout(FILE* _Nonnull fp, disk_layout_t* _Nonnull lp)
{
    SMG_Header hdr;

    errno = 0;
    const size_t nHdrBytes = fread(&hdr, 1, sizeof(SMG_Header), fp);
    if (ferror(fp)) {
        return io_error();
    }

    if (nHdrBytes == sizeof(SMG_Header) && hdr.signature == htobe32(SMG_SIGNATURE)) {
        const uint32_t headerSize = be32toh(hdr.headerSize);
        const uint32_t blockSize = be32toh(hdr.blockSize);
        const uint64_t blockCount = be64toh(hdr.physicalBlockCount);        // size of the disk
        const uint64_t storedBlockCount = be64toh(hdr.logicalBlockCount);   // blocks stored in the file

        // The header size must fit in the 'long' that fseek() takes (32 bits on Windows)
        if (headerSize < sizeof(SMG_Header) || (unsigned long)headerSize > (unsigned long)LONG_MAX
            || blockSize < SMG_MIN_BLOCK_SIZE || !ispow2_sz(blockSize)
            || blockCount == 0 || blockCount > SIZE_MAX / blockSize
            || storedBlockCount > blockCount) {
            return EINVAL;
        }

        lp->params.format = DD_FORMAT_SERENA;
        lp->params.blockSize = blockSize;
        lp->params.blocksPerDisk = (size_t)blockCount;
        lp->dataOffset = (long)headerSize;
        lp->storedBlockCount = (blkcnt_t)storedBlockCount;
        lp->options = be32toh(hdr.options);
        return EOK;
    }


    // Not a Serena disk image. Find out whether the file has the exact size of
    // a DD or a HD ADF
    char buf[4096];
    size_t fileSize = 0;

    rewind(fp);
    for (;;) {
        const size_t nBytesRead = fread(buf, 1, sizeof(buf), fp);

        fileSize += nBytesRead;
        if (nBytesRead < sizeof(buf) || fileSize > ADF_HD_FILE_SIZE) {
            break;
        }
    }
    if (ferror(fp)) {
        return io_error();
    }

    if (fileSize == ADF_DD_FILE_SIZE) {
        lp->params.format = DD_FORMAT_AMIGA_DD;
        lp->params.blocksPerDisk = ADF_DD_BLOCK_COUNT;
    }
    else if (fileSize == ADF_HD_FILE_SIZE) {
        lp->params.format = DD_FORMAT_AMIGA_HD;
        lp->params.blocksPerDisk = ADF_HD_BLOCK_COUNT;
    }
    else {
        return EINVAL;
    }

    lp->params.blockSize = ADF_SECTOR_DATA_SIZE;
    lp->dataOffset = 0;
    lp->storedBlockCount = lp->params.blocksPerDisk;
    lp->options = 0;

    return EOK;
}

static errno_t _RamContainer_Create(const dd_disk_params_t* _Nonnull params, RamContainerRef _Nullable * _Nonnull pOutSelf)
{
    RamContainerRef self;

    if (params->blockSize == 0 || !ispow2_sz(params->blockSize) || params->blocksPerDisk == 0) {
        return EINVAL;
    }
    if (params->blocksPerDisk > SIZE_MAX / params->blockSize) {
        return EFBIG;
    }

    const errno_t err = FSContainer_Create(class(RamContainer), params->blocksPerDisk, params->blockSize, 0, (FSContainerRef*)&self);
    if (err != EOK) {
        return err;
    }

    // Blocks that aren't loaded from the disk image file read as zeros
    self->diskImage = calloc(params->blocksPerDisk, params->blockSize);
    self->mappedFlags = calloc(params->blocksPerDisk, sizeof(uint8_t));
    if (self->diskImage == NULL || self->mappedFlags == NULL) {
        Object_Release(self);
        return ENOMEM;
    }

    self->blockShift = log2_ceil_sz(params->blockSize);
    self->blockMask = params->blockSize - 1;
    self->lowestWrittenToLba = ~0;
    self->highestWrittenToLba = 0;
    self->format = params->format;

    *pOutSelf = self;
    return EOK;
}

errno_t RamContainer_Open(const char* _Nonnull path, int flags, const dd_disk_params_t* _Nullable params, RamContainerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    RamContainerRef self = NULL;
    FILE* fp = NULL;
    dd_disk_params_t dip;
    disk_layout_t layout;
    const bool isCreate = ((flags & DDO_CREAT) == DDO_CREAT) ? true : false;
    const char* mode = flags_to_fopen_mode(flags);

    if (mode == NULL) {
        return EINVAL;
    }

    fp = fopen(path, mode);
    if (fp == NULL) {
        return errno;
    }

    if (!isCreate) {
        err = parse_disk_layout(fp, &layout);
        throw_iferr(err);

        errno = 0;
        if (fseek(fp, layout.dataOffset, SEEK_SET) != 0) {
            throw(io_error());
        }
        dip = layout.params;
    }
    else if (params) {
        dip = *params;
    }
    else {
        throw(EINVAL);
    }

    
    err = _RamContainer_Create(&dip, &self);
    throw_iferr(err);


    if (!isCreate) {
        // Load the stored blocks. The remaining blocks of a Serena disk image are zero
        if (layout.storedBlockCount > 0) {
            errno = 0;
            if (fread(self->diskImage, dip.blockSize, layout.storedBlockCount, fp) != layout.storedBlockCount) {
                // A file that is shorter than its header says is not a valid disk image
                throw((ferror(fp)) ? io_error() : EINVAL);
            }

            // The next sync must write all stored blocks back
            self->highestWrittenToLba = layout.storedBlockCount - 1;
        }
        self->smgOptions = layout.options;
        rewind(fp);
    }
    else {
        self->isDirty = true;
    }
    self->fp = fp;
    fp = NULL;

    *pOutSelf = self;
    return EOK;

catch:
    if (fp) {
        fclose(fp);
        if (isCreate) {
            remove(path);
        }

        Object_Release(self);
    }
    return err;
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

    if (lba >= FSContainer_GetBlockCount(self)) {
        return ENXIO;
    }

    if (self->mappedFlags[lba]) {
        abort();
        //XXX for now. Should really wait until the block has been unmapped
    }

    switch (mode) {
        case kMapBlock_ReadOnly:
        case kMapBlock_Update:
        case kMapBlock_Replace:
        case kMapBlock_Cleared:
            blk->token = lba + 1;
            blk->data = &self->diskImage[lba << self->blockShift];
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

    const blkno_t lba = token - 1;
    if (lba >= FSContainer_GetBlockCount(self)) {
        return ENXIO;
    }

    switch (mode) {
        case kWriteBlock_None:
            self->mappedFlags[lba] = false;
            break;

        case kWriteBlock_Sync:
        case kWriteBlock_Deferred:
            if (lba < self->lowestWrittenToLba) {
                self->lowestWrittenToLba = lba;
            }
            if (lba > self->highestWrittenToLba) {
                self->highestWrittenToLba = lba;
            }

            self->isDirty = true;
            self->mappedFlags[lba] = false;
            break;

        default:
            abort();
            break;
    }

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
        hdr.options = htobe32(self->smgOptions);

        if (fwrite(&hdr, SMG_HEADER_SIZE, 1, self->fp) != 1) {
            return io_error();
        }
    }

    blkcnt_t nBlocksToWrite = blockCount;
    if (self->format == DD_FORMAT_SERENA) {
        nBlocksToWrite = __min(nBlocksToWrite, self->highestWrittenToLba + 1);
    }

    if (fwrite(self->diskImage, blockSize, nBlocksToWrite, self->fp) != nBlocksToWrite) {
        return io_error();
    }
    if (fflush(self->fp) != 0) {
        return io_error();
    }

    self->isDirty = false;

    return EOK;
}

bool RamContainer_IsReadOnly(RamContainerRef _Nonnull self)
{
    return ((self->smgOptions & SMG_OPTION_READONLY) == SMG_OPTION_READONLY) ? true : false;
}

void RamContainer_GetDiskInfo(RamContainerRef _Nonnull self, dd_disk_info_t* _Nonnull info)
{
    switch (self->format) {
        case DD_FORMAT_SERENA:
            info->format = DD_FORMAT_SERENA;
            info->cylindersPerDisk = 1;
            info->headsPerCylinder = 1;
            info->sectorsPerTrack = (uint64_t)self->highestWrittenToLba + 1ull;
            info->bytesPerSector = FSContainer_GetBlockSize(self);
            info->physicalOffset = SMG_HEADER_SIZE;
            info->physicalSize = FSContainer_GetBlockCount(self) * info->bytesPerSector;
            break;

        case DD_FORMAT_AMIGA_DD:
            info->format = DD_FORMAT_AMIGA_DD;
            info->cylindersPerDisk = ADF_CYLS_PER_DISK;
            info->headsPerCylinder = ADF_HEADS_PER_CYL;
            info->sectorsPerTrack = ADF_DD_SECS_PER_TRACK;
            info->bytesPerSector = ADF_SECTOR_DATA_SIZE;
            info->physicalOffset = 0;
            info->physicalSize = info->cylindersPerDisk * info->headsPerCylinder * info->sectorsPerTrack * info->bytesPerSector;
            break;

        case DD_FORMAT_AMIGA_HD:
            info->format = DD_FORMAT_AMIGA_HD;
            info->cylindersPerDisk = ADF_CYLS_PER_DISK;
            info->headsPerCylinder = ADF_HEADS_PER_CYL;
            info->sectorsPerTrack = ADF_HD_SECS_PER_TRACK;
            info->bytesPerSector = ADF_SECTOR_DATA_SIZE;
            info->physicalOffset = 0;
            info->physicalSize = info->cylindersPerDisk * info->headsPerCylinder * info->sectorsPerTrack * info->bytesPerSector;
            break;

        default:
            abort();
            break;
    }
}


class_func_defs(RamContainer, FSContainer,
override_func_def(deinit, RamContainer, Object)
override_func_def(mapBlock, RamContainer, FSContainer)
override_func_def(unmapBlock, RamContainer, FSContainer)
);
