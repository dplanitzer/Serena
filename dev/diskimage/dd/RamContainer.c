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


static int parse_disk_params(FILE* fp, dd_disk_params_t* params, size_t* dataOffset)
{
    SMG_Header smgHdr;

    fseek(fp, 0, SEEK_END);
    const long fileSize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    if (fileSize < sizeof(SMG_Header)) {
        errno = EINVAL;
        return -1;
    }
    if (fread(&smgHdr, sizeof(SMG_Header), 1, fp) != 1) {
        return -1;
    }

    if (smgHdr.signature == htobe32(SMG_SIGNATURE)) {
        params->format = DD_FORMAT_SERENA;
        params->blockSize = be32toh(smgHdr.blockSize);
        params->blocksPerDisk = be32toh(smgHdr.logicalBlockCount);
        *dataOffset = be32toh(smgHdr.headerSize);
    }
    else if (fileSize == ADF_CYLS_PER_DISK*ADF_HEADS_PER_CYL*ADF_DD_SECS_PER_TRACK*ADF_SECTOR_DATA_SIZE) {
        params->format = DD_FORMAT_AMIGA_DD;
        params->blockSize = ADF_SECTOR_DATA_SIZE;
        params->blocksPerDisk = ADF_CYLS_PER_DISK * ADF_HEADS_PER_CYL * ADF_DD_SECS_PER_TRACK;
        *dataOffset = 0;
    }
    else if (fileSize == ADF_CYLS_PER_DISK*ADF_HEADS_PER_CYL*ADF_HD_SECS_PER_TRACK*ADF_SECTOR_DATA_SIZE) {
        params->format = DD_FORMAT_AMIGA_DD;
        params->blockSize = ADF_SECTOR_DATA_SIZE;
        params->blocksPerDisk = ADF_CYLS_PER_DISK * ADF_HEADS_PER_CYL * ADF_DD_SECS_PER_TRACK;
        *dataOffset = 0;
    }
    else {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

static errno_t _RamContainer_Create(const dd_disk_params_t* _Nonnull params, RamContainerRef _Nullable * _Nonnull pOutSelf)
{
    RamContainerRef self;

    const errno_t err = FSContainer_Create(class(RamContainer), params->blocksPerDisk, params->blockSize, 0, (FSContainerRef*)&self);
    if (err != EOK) {
        return err;
    }

    self->diskImage = malloc(params->blocksPerDisk * params->blockSize);
    self->mappedFlags = calloc(params->blocksPerDisk, sizeof(uint8_t));
    if (self->diskImage == NULL || self->mappedFlags == NULL) {
        Object_Release(self);
        return ENOMEM;
    }

    self->blockShift = log2_sz(params->blockSize);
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
    RamContainerRef self;
    dd_disk_params_t dip;
    size_t dataOffset;
    const bool isCreate = ((flags & DDO_CREAT) == DDO_CREAT) ? true : false;
    const char* mode = flags_to_fopen_mode(flags);

    if (mode == NULL) {
        return EINVAL;
    }

    FILE* fp = fopen(path, mode);
    if (fp == NULL) {
        return errno;
    }

    if (!isCreate) {
        if (parse_disk_params(fp, &dip, &dataOffset) < 0) {
            fclose(fp);
            return -1;
        }

        fseek(fp, dataOffset, SEEK_SET);
    }
    else if (params) {
        dip = *params;
    }
    else {
        fclose(fp);
        return EINVAL;
    }

    
    err = _RamContainer_Create(&dip, &self);
    if (err != EOK) {
        fclose(fp);
        return err;
    }


    self->fp = fp;
    if (!isCreate) {
        if (fread(self->diskImage, dip.blockSize, dip.blocksPerDisk, self->fp) != dip.blocksPerDisk) {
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
            info->format = DD_FORMAT_AMIGA_DD;
            info->cylindersPerDisk = ADF_CYLS_PER_DISK;
            info->headsPerCylinder = ADF_HEADS_PER_CYL;
            info->sectorsPerTrack = ADF_DD_SECS_PER_TRACK;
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
