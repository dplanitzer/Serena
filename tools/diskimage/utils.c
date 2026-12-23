// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <errno.h>
#include <stdio.h>

// Converts a disk address to a LBA address. Note that cylinder and head
// parameters are 0-based while the sector parameter is 1-based.
// https://en.wikipedia.org/wiki/Cylinder-head-sector
int di_lba_from_disk_addr(size_t* _Nonnull pOutLba, const dd_disk_info_t* _Nonnull info, const di_addr_t* _Nonnull addr)
{
    switch (addr->type) {
        case di_addr_type_lba:
            *pOutLba = addr->u.lba;
            break;

        case di_addr_type_chs:
            if (addr->u.chs.cylinder >= info->cylindersPerDisk
                || addr->u.chs.head >= info->headsPerCylinder
                || addr->u.chs.sector == 0
                || addr->u.chs.sector > info->sectorsPerTrack) {
                errno = ERANGE;
                return -1;
            }
            else {
                *pOutLba = (addr->u.chs.cylinder * info->headsPerCylinder + addr->u.chs.head) * info->sectorsPerTrack + (addr->u.chs.sector - 1);
            }
            break;

        default:
            abort();
            break;
    }

    return 0;
}

// Converts a LBA-style disk address to a CHS-style disk address.
void di_chs_from_lba(di_chs_t* _Nonnull chs, const dd_disk_info_t* _Nonnull info, size_t lba)
{
    chs->cylinder = lba / (info->headsPerCylinder * info->sectorsPerTrack);
    chs->head = (lba / info->sectorsPerTrack) % info->headsPerCylinder;
    chs->sector = (lba % info->sectorsPerTrack) + 1;
}

// Returns the LBA of the first sector and the number of sectors of the disk
// slice 'slice'. Fails with ERANGE if the slice doesn't fit on the disk.
int di_slice_extent(const dd_disk_info_t* _Nonnull info, const di_slice_t* _Nonnull slice, size_t* _Nonnull pOutLba, size_t* _Nonnull pOutSectorCount)
{
    const size_t sectorsPerDisk = info->physicalSize / info->bytesPerSector;
    size_t lba, sectorCount;

    switch (slice->type) {
        case di_slice_type_sector:
            sectorCount = 1;
            break;

        case di_slice_type_track:
            sectorCount = info->sectorsPerTrack;
            break;

        default:
            abort();
            break;
    }

    if (di_lba_from_disk_addr(&lba, info, &slice->start) < 0) {
        return -1;
    }
    if (lba >= sectorsPerDisk || sectorCount > sectorsPerDisk - lba) {
        errno = ERANGE;
        return -1;
    }

    *pOutLba = lba;
    *pOutSectorCount = sectorCount;
    return 0;
}

int di_commit_disk(dd_disk_t _Nonnull disk, const char* _Nonnull dmgPath, int r)
{
    if (r != 0) {
        const int saved = errno;

        dd_close_disk(disk, 0);
        errno = saved;
        return r;
    }

    if (dd_close_disk(disk, DDC_SYNC) < 0) {
        di_note_error_path(dmgPath);
        return -1;
    }

    return 0;
}

char* di_byte_size(uint64_t msize, char* buf)
{
#define N_UNITS 5
    static const char* postfix[N_UNITS] = { "", "KB", "MB", "GB", "TB" };
    static int precision[N_UNITS] = { 0, 0, 2, 2, 3 };
    double unit_size = msize;
    int i = 0;

    for (;;) {
        if (unit_size < 1024ull || i == N_UNITS - 1) {
            // Not snprintf() because this file is compiled with _ANSI_SOURCE, which
            // hides it on macOS. The longest possible result is "16777216.000TB"
            sprintf(buf, "%.*f", precision[i], unit_size);
            strcat(buf, postfix[i]);
            break;
        }

        unit_size /= 1024.0;
        i++;
    }

    return buf;
}
