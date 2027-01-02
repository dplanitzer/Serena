// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#include "dd.h"
#include <ext/endian.h>
#include <kpi/sefs_format.h>
#include <machine/amiga/bootblock.h>
#include <errno.h>
#include <string.h>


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

int dd_write_boot_block(dd_disk_t disk, const void* data, size_t size)
{
    union {
        ami_bootblock_t bb;
        uint32_t        u32[AMI_BOOTBLOCK_SIZE / sizeof(uint32_t)];
        uint8_t         u8[AMI_BOOTBLOCK_SIZE];
    } buf;
    dd_disk_info_t info;

    dd_disk_info(disk, &info);
    if (info.bytesPerSector * kSFSVolume_BootAreaBlockCount != AMI_BOOTBLOCK_SIZE) {
        errno = EINVAL;
        return -1;
    }
    if (size < offsetof(ami_bootblock_t, code) || size > AMI_BOOTBLOCK_SIZE) {
        errno = EINVAL;
        return -1;
    }

    memset(&buf, 0, sizeof(buf));
    memcpy(buf.u8, data, size);
    if (be32toh(buf.bb.signature) != AMI_BOOTBLOCK_SIGNATURE) {
        errno = EINVAL;
        return -1;
    }

    buf.bb.checksum = 0;
    buf.bb.checksum = htobe32(calc_boot_block_checksum(buf.u32));

    for (size_t i = 0; i < kSFSVolume_BootAreaBlockCount; i++) {
        dd_block_t blk;

        if (dd_map_block(disk, kSFSVolume_BootAreaBno + i, DDM_REPLACE, &blk) < 0) {
            return -1;
        }
        memcpy(blk.data, &buf.u8[i * info.bytesPerSector], info.bytesPerSector);
        if (dd_unmap_block(disk, &blk, DDU_SYNC) < 0) {
            return -1;
        }
    }

    return 0;
}
