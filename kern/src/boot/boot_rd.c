//
//  boot_rd.c
//  kernel
//
//  Created by Dietmar Planitzer on 5/11/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <stdint.h>
#include <ext/bit.h>
#include <ext/endian.h>
#include <driver/IOPlatformExpert.h>
#include <driver/disk/vdm.h>
#include <kern/log.h>
#include <kpi/fd.h>
#include <kpi/smg.h>
#include "boot.h"

// Smallest block size that we accept in a boot disk image
#define SMG_MIN_BLOCK_SIZE  512


// Checks whether the platform expert is able to provide a boot-able disk image
// for a ROM/RAM disk and creates a ROM/RAM disk with the name '/vd-bus/rd0' from
// that image if so. Otherwise does nothing.
void auto_discover_boot_rd(void)
{
    decl_try_err();
    size_t maxSize = 0;
    const SMG_Header* _Nullable smg_hdr = IOPlatformExpert_GetBootImage(gIOPlatformExpert, &maxSize);

    if (smg_hdr == NULL) {
        return;
    }


    // The header is stored big endian. 'physicalBlockCount' is the size of the
    // disk and 'logicalBlockCount' is the number of blocks that are actually
    // stored in the image. All blocks past that are zero.
    const uint32_t headerSize = be32toh(smg_hdr->headerSize);
    const uint32_t blockSize = be32toh(smg_hdr->blockSize);
    const uint64_t blockCount = be64toh(smg_hdr->physicalBlockCount);
    const uint64_t storedBlockCount = be64toh(smg_hdr->logicalBlockCount);
    const uint32_t options = be32toh(smg_hdr->options);

    if (maxSize < SMG_HEADER_SIZE || headerSize < SMG_HEADER_SIZE || headerSize > maxSize
        || blockSize < SMG_MIN_BLOCK_SIZE || !ispow2_sz(blockSize)
        || blockCount == 0ull || blockCount > (uint64_t)(SIZE_MAX / blockSize)
        || storedBlockCount > blockCount
        || storedBlockCount > (uint64_t)((maxSize - headerSize) / blockSize)) {
        printf("rd0: invalid boot disk image\n");
        return;
    }


    // A read-only image is referenced in place. Otherwise we create a RAM disk
    // and copy the image into it, so that the disk is writable.
    const char* dmg = ((const char*)smg_hdr) + headerSize;
    int type;

    if ((options & SMG_OPTION_READONLY) == SMG_OPTION_READONLY) {
        type = VDM_TYPE_REF_ROM;
    }
    else {
        type = VDM_TYPE_RAM;
    }

    err = vdm_create_disk(type, "rd0", blockSize, (scnt_t)blockCount, dmg, (scnt_t)storedBlockCount);
    if (err != EOK) {
        printf("rd0: unable to create the boot disk (%d)\n", err);
    }
}
