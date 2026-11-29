//
//  cmd_describe.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <stdio.h>
#include <stdlib.h>

errno_t cmd_describe_disk(const char* _Nonnull dmgPath)
{
    decl_try_err();
    dd_disk_info_t info;
    const char* formatName;

    err = di_describe_diskimage(dmgPath, &info);
    if (err != EOK) {
        return err;
    }

    switch (info.format) {
        case DD_FORMAT_AMIGA_DD:    formatName = "Amiga DD Floppy"; break;
        case DD_FORMAT_AMIGA_HD:    formatName = "Amiga HD Floppy"; break;
        case DD_FORMAT_SERENA:             formatName = "Serena Disk Image"; break;
        default:                            abort(); break;
    }

    printf("Type: %s\n\n", formatName);

    if (info.format == DD_FORMAT_SERENA) {
        printf("Logical Size: %zi Blocks\n", info.cylindersPerDisk);
        printf("Physical Size: %zi Blocks\n\n", info.physicalSize / info.bytesPerSector);
        printf("Sector Size: %ziB\n", info.bytesPerSector);
        printf("Disk Size:   %ziKB\n", info.physicalSize / 1024);
    }
    else {
        printf("Cylinders: %zi\n", info.cylindersPerDisk);
        printf("Heads:     %zi\n", info.headsPerCylinder);
        printf("Sectors:   %zi\n\n", info.sectorsPerTrack);
        printf("Sector Size: %ziB\n", info.bytesPerSector);
        printf("Disk Size:   %ziKB\n", info.physicalSize / 1024);
    }

    return EOK;
}
