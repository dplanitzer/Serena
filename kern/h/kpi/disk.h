// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef _KPI_DISK_H
#define _KPI_DISK_H 1

#include <kpi/ioctl.h>
#include <kpi/types.h>
#include <stdint.h>


// Disk platter diameters
#define DISK_DIAM_UNKNOWN   0
#define DISK_DIAM_2_5       250
#define DISK_DIAM_3         300
#define DISK_DIAM_3_5       350
#define DISK_DIAM_5_25      525
#define DISK_DIAM_8         800


// Drive flags
#define DRIVE_FLAG_FIXED        0x0001
#define DRIVE_FLAG_READ_ONLY    0x0002

// Information about the disk drive
typedef struct drive_info {
    uint16_t    platter;
    uint32_t    flags;          // drive flags 
} drive_info_t;

// Returns information about a disk drive. Use the IOCMD_DRV_GET_CATEGORIES
// call and look at the IODISK category to find out what kind of disk drive this
// is.
// get_drive_info(drive_info_t* _Nonnull pOutInfo)
#define IOCMD_DISK_DRIVE \
IOCMD_MAKE(IOPROTO_DISK, 1, _IOCMD_ACC_RDWR, _IOCMD_FLAG_INFO)


// Disk flags
#define DISK_FLAG_REMOVABLE 0x0001
#define DISK_FLAG_READ_ONLY 0x0002

// Disk information
typedef struct disk_info {
    size_t      heads;              // heads per cylinder
    size_t      cylinders;
    scnt_t      sectorsPerTrack;
    scnt_t      sectorsPerDisk;
    scnt_t      sectorsPerRdwr;     // number of consecutive sectors that the drive hardware reads/writes from/to this disk. Usually 1 but may be the same as 'sectorsPerTrack' if the disk hardware reads/writes whole tracks in a single I/O operation. May be used to implement sector clustering
    size_t      sectorSize;
    uint32_t    diskId;             // unique id starting at 1, incremented every time a new disk is inserted into the drive
    uint32_t    flags;              // disk flags
} disk_info_t;

// Returns information about the disk that is currently in the drive.
// ENOMEDIUM is returned if no disk is in the drive. Also works if the disk was
// opened for writing only since a writer has to know the sector size.
// If the drive was opened with O_INFONLY: returns what the client that has the drive
// open sees, e.g. EDISKCHANGE if the disk of a mounted filesystem was replaced. Checks
// which disk is in the drive if nobody has it open.
// get_disk_info(disk_info_t* _Nonnull pOutInfo)
#define IOCMD_DISK_MEDIA \
IOCMD_MAKE(IOPROTO_DISK, 2, _IOCMD_ACC_RDWR, _IOCMD_FLAG_INFO)


// Formats all sectors on the disk. 'The data portion of all sectors is filled
// with the byte 'fillByte'. Blocks the caller until the whole disk has been
// formatted. Returns ENOTSUP if this command is not supported by the disk
// driver. You should attempt to use FormatTrack() instead in this case.
// format_disk(char fillByte)
#define IOCMD_DISK_FORMAT \
IOCMD_MAKE(IOPROTO_DISK, 3, _IOCMD_ACC_WR, 0)


// Formats a track of 'sectorsPerTrack' consecutive sectors starting at the
// current position (rounded down to the closest track start). The data portion
// of every sector is filled with 'fillByte'. The caller will be blocked until
// all data has been written to disk or an error is encountered.
// format(char fillByte)
#define IOCMD_DISK_FORMAT_TRACK \
IOCMD_MAKE(IOPROTO_DISK, 4, _IOCMD_ACC_WR, 0)


// Checks whether a disk was inserted into the drive and updates the drive state
// accordingly. Opening a disk drive does this automatically. So you only need to
// call this function if you've received a EDISKCHANGE or ENOMEDIUM error from any of
// the other disk related calls and you want to continue with a new disk without
// closing and reopening the drive. Note that an empty drive doesn't notice a new
// disk on its own: all disk related calls continue to return ENOMEDIUM until you
// call this function. Returns EOK even if there is no disk in the drive. Use
// IOCMD_DISK_MEDIA to find out whether there is one.
// sense_disk(void)
#define IOCMD_DISK_SENSE \
IOCMD_MAKE(IOPROTO_DISK, 5, _IOCMD_ACC_RDWR, 0)

#endif /* _KPI_DISK_H */
