// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "IORAMDiskDevice.h"
#include <string.h>
#include <ext/bit.h>
#include <ext/math.h>
#include <handler/IODiskHandler.h>
#include <kern/kalloc.h>


typedef struct DiskExtent {
    queue_node_t   node;
    blkno_t     firstSectorIndex;
    char        data[1];
} DiskExtent;


#define MAX_NAME_LENGTH 8

// All ivars are only accessed on the I/O vcpu
final_class_ivars(IORAMDiskDevice, IOSynchronousDiskDevice,
    queue_t       extents;            // Sorted ascending by 'firstSectorIndex'
    blkcnt_t    extentSectorCount;  // How many blocks an extent stores
    scnt_t      sectorCount;
    size_t      sectorShift;
    size_t      sectorSize;
    char        fillByte;
    char        name[MAX_NAME_LENGTH + 1];
);

IOCATS_DEF(g_cats, IODISK_RAMDISK);


errno_t IORAMDiskDevice_Create(const char* _Nonnull name, size_t sectorSize, scnt_t sectorCount, scnt_t extentSectorCount, IORAMDiskDeviceRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    IORAMDiskDeviceRef self = NULL;

    if (!ispow2_sz(sectorSize) || sectorCount == 0 || extentSectorCount == 0) {
        throw(EINVAL);
    }

    drive_info_t drvi;
    drvi.platter = DISK_DIAM_UNKNOWN;
    drvi.flags = DRIVE_FLAG_FIXED;

    try(IOSynchronousDiskDevice_Create(class(IORAMDiskDevice), g_cats, &drvi, (IODriverRef*)&self));
    self->extentSectorCount = __min(extentSectorCount, sectorCount);
    self->sectorCount = sectorCount;
    self->sectorShift = log2_ceil_sz(sectorSize);
    self->sectorSize = sectorSize;
    self->fillByte = 0;
    strncpy(self->name, name, MAX_NAME_LENGTH);

catch:
    *pOutSelf = self;
    return err;
}

void IORAMDiskDevice_deinit(IORAMDiskDeviceRef _Nonnull self)
{
    queue_for_each(&self->extents, DiskExtent, it,
        kfree(it);
    )
}

void IORAMDiskDevice_doSenseDisk(IORAMDiskDeviceRef _Nonnull self)
{
    // The disk never changes
    if (!IOSynchronousDiskDevice_IsDiskChangePending(self)) {
        return;
    }

    IOSensedDisk info;
    info.sectorsPerTrack = self->sectorCount;
    info.heads = 1;
    info.cylinders = 1;
    info.sectorSize = self->sectorSize;
    info.sectorsPerRdwr = 1;
    info.flags = 0;
    IOSynchronousDiskDevice_NoteSensedDisk((IOSynchronousDiskDeviceRef)self, &info);
}

errno_t IORAMDiskDevice_getDriverDFSInfo(IORAMDiskDeviceRef _Nonnull self, IODFSInfo* _Nonnull info)
{
    strncpy(info->name, self->name, kIODFSMaxName);
    info->func = IODiskHandler_Create;
    info->uid = UID_ROOT;
    info->gid = GID_ROOT;
    info->perms = fs_perms_from_octal(0666);

    return EOK;
}

// Tries to find the disk extent that contains the given sector index. This disk
// extent is returned if it exists. Also returns the disk extent that exists and
// is closest to the given sector index and whose 'firstSectorIndex' is <= the
// given sector index. 
static DiskExtent* _Nullable IORAMDiskDevice_GetDiskExtentForSectorIndex_Locked(IORAMDiskDeviceRef _Nonnull self, blkno_t lba, DiskExtent* _Nullable * _Nullable pOutDiskExtentBeforeSectorIndex)
{
    DiskExtent* pPrevExtent = NULL;
    DiskExtent* pExtent = NULL;
    const blkcnt_t extentSectorCount = self->extentSectorCount;

    queue_for_each(&self->extents, DiskExtent, it,
        const blkno_t firstSectorIndex = it->firstSectorIndex;

        if (lba >= firstSectorIndex && lba < (firstSectorIndex + extentSectorCount)) {
            pExtent = it;
            break;
        }
        else if (lba < firstSectorIndex) {
            break;
        }

        pPrevExtent = it;
    )

    if (pOutDiskExtentBeforeSectorIndex) {
        *pOutDiskExtentBeforeSectorIndex = pPrevExtent;
    }
    return pExtent;
}

errno_t IORAMDiskDevice_getSector(IORAMDiskDeviceRef _Nonnull self, const chs_t* _Nonnull chs, uint8_t* _Nonnull data, size_t secSize)
{
    DiskExtent* pExtent = IORAMDiskDevice_GetDiskExtentForSectorIndex_Locked(self, chs->s, NULL);

    if (pExtent) {
        // Request for a sector that was previously written to -> return the sector
        memcpy(data, &pExtent->data[(chs->s - pExtent->firstSectorIndex) << self->sectorShift], secSize);
    }
    else {
        // Request for a sector that hasn't been written to yet -> return the fill byte
        memset(data, self->fillByte, secSize);
    }

    return EOK;
}

// Adds a new extent after 'pPrevExtent' and before 'pPrevExtent'->next. All sectors
// in the newly allocated extent are filled with the fill byte because this is what a
// read of a sector returns that hasn't been written to yet. 'firstSectorIndex' is
// the index of the first sector in the newly allocated extent. Remember that we
// allocate extents on demand which means that the end of 'pPrevExtent' is not
// necessarily the beginning of the new extent in terms of sector numbers.
static errno_t IORAMDiskDevice_AddExtentAfter_Locked(IORAMDiskDeviceRef _Nonnull self, blkno_t firstSectorIndex, DiskExtent* _Nullable pPrevExtent, DiskExtent* _Nullable * _Nonnull pOutExtent)
{
    decl_try_err();
    DiskExtent* pExtent = NULL;
    const size_t dataSize = self->extentSectorCount << self->sectorShift;

    try(kalloc(sizeof(DiskExtent) - 1 + dataSize, (void**)&pExtent));
    memset(pExtent->data, self->fillByte, dataSize);
    queue_insert(&self->extents, &pExtent->node, (pPrevExtent) ? &pPrevExtent->node : NULL);
    pExtent->firstSectorIndex = firstSectorIndex;

catch:
    *pOutExtent = pExtent;
    return err;
}

errno_t IORAMDiskDevice_putSector(IORAMDiskDeviceRef _Nonnull self, const chs_t* _Nonnull chs, const uint8_t* _Nonnull data, size_t secSize)
{
    decl_try_err();

    DiskExtent* pPrevExtent;
    DiskExtent* pExtent = IORAMDiskDevice_GetDiskExtentForSectorIndex_Locked(self, chs->s, &pPrevExtent);
    
    if (pExtent == NULL) {
        // Extent doesn't exist yet for the range intersected by 'ba'. Allocate
        // it. All its other sectors start out with the fill byte.
        err = IORAMDiskDevice_AddExtentAfter_Locked(self, (chs->s / self->extentSectorCount) * self->extentSectorCount, pPrevExtent, &pExtent);
    }

    if (pExtent) {
        memcpy(&pExtent->data[(chs->s - pExtent->firstSectorIndex) << self->sectorShift], data, secSize);
    }

    return err;
}

errno_t IORAMDiskDevice_LoadImage(IORAMDiskDeviceRef _Nonnull self, const void* _Nonnull image, scnt_t sectorCount)
{
    decl_try_err();
    const uint8_t* sp = image;
    chs_t chs;

    if (sectorCount > self->sectorCount) {
        return EINVAL;
    }

    // See IORAMDiskDevice_doSenseDisk(): all sectors are on a single track
    chs.c = 0;
    chs.h = 0;
    for (chs.s = 0; chs.s < sectorCount && err == EOK; chs.s++) {
        err = IORAMDiskDevice_putSector(self, &chs, sp, self->sectorSize);
        sp += self->sectorSize;
    }

    return err;
}


errno_t IORAMDiskDevice_doFormatDisk(IORAMDiskDeviceRef _Nonnull self, char fillByte)
{
    queue_for_each(&self->extents, DiskExtent, it,
        kfree(it);
    )

    self->extents = QUEUE_INIT;
    self->fillByte = fillByte;

    return EOK;
}


class_func_defs(IORAMDiskDevice, IOSynchronousDiskDevice,
override_func_def(deinit, IORAMDiskDevice, Object)
override_func_def(getDriverDFSInfo, IORAMDiskDevice, IODiskDevice)
override_func_def(getSector, IORAMDiskDevice, IOSynchronousDiskDevice)
override_func_def(putSector, IORAMDiskDevice, IOSynchronousDiskDevice)
override_func_def(doFormatDisk, IORAMDiskDevice, IOSynchronousDiskDevice)
override_func_def(doSenseDisk, IORAMDiskDevice, IOSynchronousDiskDevice)
);
