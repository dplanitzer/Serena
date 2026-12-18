//
//  vdm.c
//  kernel
//
//  Created by Dietmar Planitzer on 5/11/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "vdm.h"
#include <ext/limits.h>
#include <driver/IOPlatformExpert.h>
#include <driver/disk/RamDisk.h>
#include <driver/disk/RomDisk.h>
#include <kpi/fd.h>


errno_t vdm_create_disk(int type, const char* _Nonnull name, size_t sectorSize, scnt_t sectorCount, const void* _Nullable image, scnt_t imageSectorCount)
{
    decl_try_err();
    IODriverRef dp = NULL;
    ssize_t nBytesToWrite = 0, nBytesWritten;

    if (sectorSize == 0 || sectorCount == 0) {
        throw(EIO);
    }
    if (imageSectorCount > sectorCount || (image == NULL && imageSectorCount > 0)
        || imageSectorCount > SSIZE_MAX / sectorSize) {
        throw(EINVAL);
    }

    switch (type) {
        case VDM_TYPE_RAM:
            err = RamDisk_Create(name, sectorSize, sectorCount, 128, (RamDiskRef*)&dp);
            nBytesToWrite = (ssize_t)(sectorSize * imageSectorCount);
            break;

        case VDM_TYPE_REF_ROM:
            err = RomDisk_Create(name, image, sectorSize, sectorCount, imageSectorCount, false, (RomDiskRef*)&dp);
            break;

        default:
            err = EINVAL;
            break;
    }
    throw_iferr(err);


    // Copy the image into the RAM disk. The RAM disk reads the sectors past the
    // end of the image as zero
    if (nBytesToWrite > 0) {
        const fd_flags_t oflags = O_WRONLY;

        err = IODriver_Open(dp, oflags);
        if (err == EOK) {
            err = DiskDriver_Write(dp, oflags, 0ll, image, nBytesToWrite, &nBytesWritten);
            if (err == EOK && nBytesWritten != nBytesToWrite) {
                err = EIO;
            }

            IODriver_Close(dp);
        }
        throw_iferr(err);
    }

    try(IODriver_Launch(dp, (IODriverRef)gIOPlatformExpert));
    

catch:
    Object_Release(dp);
    return err;
}
