// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#include "dd.h"
#include "dd_priv.h"
#include <ext/endian.h>
#include <filesystem/serenafs/SerenaFS.h>
#include <filesystem/serenafs/SfsFile.h>
#include <handler/InodeHandler.h>
#include <kpi/sefs_format.h>
#include <machine/amiga/bootblock.h>
#include <errno.h>
#include <string.h>


typedef union boot_area {
    ami_bootblock_t bb;
    uint32_t        u32[AMI_BOOTBLOCK_SIZE / sizeof(uint32_t)];
    uint8_t         u8[AMI_BOOTBLOCK_SIZE];
} boot_area_t;


// Calculates the checksum of an Amiga boot block. The checksum field has to be 0.
static uint32_t calc_boot_block_checksum(const uint32_t* _Nonnull buf)
{
    uint32_t sum = 0;

    for (size_t i = 0; i < AMI_BOOTBLOCK_SIZE / sizeof(uint32_t); i++) {
        const uint32_t v = be32toh(buf[i]);

        sum += v;
        if (sum < v) {
            sum++;
        }
    }

    return ~sum;
}

// Returns the sector size if an Amiga boot block fits exactly in the boot area of
// the disk and 0 otherwise.
static size_t get_boot_sector_size(dd_disk_t _Nonnull disk)
{
    dd_disk_info_t info;

    dd_disk_info(disk, &info);
    return (info.bytesPerSector * kSFSVolume_BootAreaBlockCount == AMI_BOOTBLOCK_SIZE) ? info.bytesPerSector : 0;
}

static int read_boot_area(dd_disk_t _Nonnull disk, size_t sectorSize, boot_area_t* _Nonnull buf)
{
    for (size_t i = 0; i < kSFSVolume_BootAreaBlockCount; i++) {
        dd_block_t blk;

        if (dd_map_block(disk, kSFSVolume_BootAreaBno + i, DDM_RDONLY, &blk) < 0) {
            return -1;
        }
        memcpy(&buf->u8[i * sectorSize], blk.data, sectorSize);
        if (dd_unmap_block(disk, &blk, DDU_NONE) < 0) {
            return -1;
        }
    }

    return 0;
}

// Updates the checksum and writes the boot block to the disk
static int write_boot_area(dd_disk_t _Nonnull disk, size_t sectorSize, boot_area_t* _Nonnull buf)
{
    buf->bb.checksum = 0;
    buf->bb.checksum = htobe32(calc_boot_block_checksum(buf->u32));

    for (size_t i = 0; i < kSFSVolume_BootAreaBlockCount; i++) {
        dd_block_t blk;

        if (dd_map_block(disk, kSFSVolume_BootAreaBno + i, DDM_REPLACE, &blk) < 0) {
            return -1;
        }
        memcpy(blk.data, &buf->u8[i * sectorSize], sectorSize);
        if (dd_unmap_block(disk, &blk, DDU_SYNC) < 0) {
            return -1;
        }
    }

    return 0;
}

int dd_write_boot_block(dd_disk_t disk, const void* data, size_t size)
{
    const size_t sectorSize = get_boot_sector_size(disk);
    boot_area_t buf;

    if (sectorSize == 0 || size < offsetof(ami_bootblock_t, code) || size > AMI_BOOTBLOCK_SIZE) {
        errno = EINVAL;
        return -1;
    }

    memset(&buf, 0, sizeof(buf));
    memcpy(buf.u8, data, size);
    if (be32toh(buf.bb.signature) != AMI_BOOTBLOCK_SIGNATURE) {
        errno = EINVAL;
        return -1;
    }

    return write_boot_area(disk, sectorSize, &buf);
}

// Returns the address of the first block of the file. Fails with EINVAL if the file
// is empty or if its blocks are not next to each other.
static errno_t get_contiguous_file_lba(SfsFileRef _Nonnull _Locked ip, size_t sectorSize, blkno_t* _Nonnull pOutLba)
{
    const uint64_t count = ((uint64_t)Inode_GetFileSize(ip) + sectorSize - 1) / sectorSize;
    blkno_t firstLba = 0;

    for (sfs_bno_t fba = 0; fba < count; fba++) {
        SfsFileBlock blk;

        const errno_t err = SfsFile_MapBlock(ip, fba, kMapBlock_ReadOnly, &blk);
        if (err != EOK) {
            return err;
        }
        SfsFile_UnmapBlock(ip, &blk, kWriteBlock_None);

        if (fba == 0) {
            firstLba = blk.lba;
        }
        // The address of a block that doesn't exist is 0
        if (blk.lba == 0 || blk.lba != firstLba + fba) {
            return EINVAL;
        }
    }

    *pOutLba = firstLba;
    return (firstLba > 0) ? EOK : EINVAL;
}

int dd_set_boot_file(dd_disk_t disk, dd_fd_t fd)
{
    const size_t sectorSize = get_boot_sector_size(disk);
    InodeRef ip = InodeHandler_GetInode(fd);
    boot_area_t buf;
    blkno_t lba;

    if (sectorSize == 0) {
        errno = EINVAL;
        return -1;
    }
    if (read_boot_area(disk, sectorSize, &buf) < 0) {
        return -1;
    }
    if (be32toh(buf.bb.signature) != AMI_BOOTBLOCK_SIGNATURE
        || be32toh(buf.bb.bootRecord.signature) != AMI_BOOTRECORD_SIGNATURE
        || be32toh(buf.bb.bootRecord.version) != AMI_BOOTRECORD_VERSION) {
        errno = EINVAL;
        return -1;
    }

    Inode_Lock(ip);
    const uint64_t size = (uint64_t)Inode_GetFileSize(ip);
    const errno_t err = get_contiguous_file_lba((SfsFileRef)ip, sectorSize, &lba);
    Inode_Unlock(ip);

    if (err != EOK) {
        errno = err;
        return -1;
    }

    const uint64_t offset = (uint64_t)lba * sectorSize;
    if (offset + size > UINT32_MAX) {
        errno = EFBIG;
        return -1;
    }

    buf.bb.bootRecord.kernelOffset = htobe32((uint32_t)offset);
    buf.bb.bootRecord.kernelSize = htobe32((uint32_t)size);

    return write_boot_area(disk, sectorSize, &buf);
}
