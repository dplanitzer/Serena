// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "vdm.h"
#include <ext/limits.h>
#include <driver/IOPlatformExpert.h>
#include <driver/disk/IORAMDiskDevice.h>
#include <driver/disk/IOROMDiskDevice.h>


errno_t vdm_create_disk(int type, const char* _Nonnull name, size_t sectorSize, scnt_t sectorCount, const void* _Nullable image, scnt_t imageSectorCount)
{
    decl_try_err();
    IODriverRef dp = NULL;

    if (sectorSize == 0 || sectorCount == 0) {
        throw(EIO);
    }
    if (imageSectorCount > sectorCount || (image == NULL && imageSectorCount > 0)
        || imageSectorCount > SSIZE_MAX / sectorSize) {
        throw(EINVAL);
    }

    switch (type) {
        case VDM_TYPE_RAM:
            err = IORAMDiskDevice_Create(name, sectorSize, sectorCount, 128, (IORAMDiskDeviceRef*)&dp);
            if (err == EOK && imageSectorCount > 0) {
                err = IORAMDiskDevice_LoadImage((IORAMDiskDeviceRef)dp, image, imageSectorCount);
            }
            break;

        case VDM_TYPE_REF_ROM:
            err = IOROMDiskDevice_Create(name, image, sectorSize, sectorCount, imageSectorCount, false, (IOROMDiskDeviceRef*)&dp);
            break;

        default:
            err = EINVAL;
            break;
    }
    throw_iferr(err);

    try(IODriver_Launch(dp, (IODriverRef)gIOPlatformExpert));
    

catch:
    Object_Release(dp);
    return err;
}
