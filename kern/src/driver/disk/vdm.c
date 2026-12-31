// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "vdm.h"
#include <ext/limits.h>
#include <driver/IOPlatformExpert.h>
#include <driver/disk/RamDisk.h>
#include <driver/disk/RomDisk.h>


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
            // XXX Copying an image into the RAM disk has to be done through the
            // driver, which doesn't exist before the disk has been launched
            if (imageSectorCount > 0) {
                throw(ENOTSUP);
            }
            err = RamDisk_Create(name, sectorSize, sectorCount, 128, (RamDiskRef*)&dp);
            break;

        case VDM_TYPE_REF_ROM:
            err = RomDisk_Create(name, image, sectorSize, sectorCount, imageSectorCount, false, (RomDiskRef*)&dp);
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
