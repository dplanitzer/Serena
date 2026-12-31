// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "IOROMDiskDevice.h"
#include <string.h>
#include <ext/bit.h>
#include <handler/IODiskHandler.h>
#include <kern/kalloc.h>


#define MAX_NAME_LENGTH 8

final_class_ivars(IOROMDiskDevice, IOSynchronousDiskDevice,
    const char* _Nonnull    diskImage;
    scnt_t                  sectorCount;
    scnt_t                  imageSectorCount;   // Sectors stored in 'diskImage'; sectors past that read as zero
    size_t                  sectorShift;
    size_t                  sectorSize;
    bool                    freeDiskImageOnClose;
    char                    name[MAX_NAME_LENGTH + 1];
);

IOCATS_DEF(g_cats, IODISK_ROMDISK);


errno_t IOROMDiskDevice_Create(const char* _Nonnull name, const void* _Nonnull pImage, size_t sectorSize, scnt_t sectorCount, scnt_t imageSectorCount, bool freeOnClose, IOROMDiskDeviceRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    IOROMDiskDeviceRef self = NULL;

    if (pImage == NULL || !ispow2_sz(sectorSize) || imageSectorCount > sectorCount) {
        throw(EINVAL);
    }

    drive_info_t drvi;
    drvi.platter = DISK_DIAM_UNKNOWN;
    drvi.flags = DRIVE_FLAG_READ_ONLY | DRIVE_FLAG_FIXED;

    try(IOSynchronousDiskDevice_Create(class(IOROMDiskDevice), g_cats, &drvi, (IODriverRef*)&self));
    self->diskImage = pImage;
    self->sectorCount = sectorCount;
    self->imageSectorCount = imageSectorCount;
    self->sectorShift = log2_ceil_sz(sectorSize);
    self->sectorSize = sectorSize;
    self->freeDiskImageOnClose = freeOnClose;
    strncpy(self->name, name, MAX_NAME_LENGTH);

catch:
    *pOutSelf = self;
    return err;
}

void IOROMDiskDevice_deinit(IOROMDiskDeviceRef _Nonnull self)
{
    if (self->freeDiskImageOnClose) {
        kfree(self->diskImage);
        self->diskImage = NULL;
    }
}


void IOROMDiskDevice_doSenseDisk(IOROMDiskDeviceRef _Nonnull self)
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
    info.flags = DISK_FLAG_READ_ONLY;
    IOSynchronousDiskDevice_NoteSensedDisk((IOSynchronousDiskDeviceRef)self, &info);
}

errno_t IOROMDiskDevice_getDriverDFSInfo(IOROMDiskDeviceRef _Nonnull self, IODFSInfo* _Nonnull info)
{
    strncpy(info->name, self->name, kIODFSMaxName);
    info->func = IODiskHandler_Create;
    info->uid = UID_ROOT;
    info->gid = GID_ROOT;
    info->perms = fs_perms_from_octal(0444);

    return EOK;
}

errno_t IOROMDiskDevice_getSector(IOROMDiskDeviceRef _Nonnull self, const chs_t* _Nonnull chs, uint8_t* _Nonnull data, size_t secSize)
{
    if (chs->s < self->imageSectorCount) {
        memcpy(data, self->diskImage + (chs->s << self->sectorShift), secSize);
    }
    else {
        memset(data, 0, secSize);
    }
    return EOK;
}


class_func_defs(IOROMDiskDevice, IOSynchronousDiskDevice,
override_func_def(deinit, IOROMDiskDevice, Object)
override_func_def(getDriverDFSInfo, IOROMDiskDevice, IODiskDevice)
override_func_def(getSector, IOROMDiskDevice, IOSynchronousDiskDevice)
override_func_def(doSenseDisk, IOROMDiskDevice, IOSynchronousDiskDevice)
);
