//
//  cmd_describe.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>
#include <stdio.h>


int cmd_describe(const char* _Nonnull dmgPath)
{
    dd_disk_info_t info;
    const char* formatName;

    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY, NULL);
    if (disk == NULL) {
        return -1;
    }

    dd_disk_info(disk, &info);

    switch (info.format) {
        case DD_FORMAT_AMIGA_DD:    formatName = "Amiga DD Floppy"; break;
        case DD_FORMAT_AMIGA_HD:    formatName = "Amiga HD Floppy"; break;
        case DD_FORMAT_SERENA:      formatName = "Serena Disk Image"; break;
        default:                    formatName = "Unknown"; break;
    }

    printf("Type: %s\n\n", formatName);

    switch (info.format) {
        case DD_FORMAT_SERENA:
            printf("Logical Size: %zi Blocks\n", info.cylindersPerDisk);
            printf("Physical Size: %zi Blocks\n\n", info.physicalSize / info.bytesPerSector);
            printf("Sector Size: %ziB\n", info.bytesPerSector);
            printf("Disk Size:   %ziKB\n", info.physicalSize / 1024);
            break;

        case DD_FORMAT_AMIGA_DD:
        case DD_FORMAT_AMIGA_HD:
            printf("Cylinders: %zi\n", info.cylindersPerDisk);
            printf("Heads:     %zi\n", info.headsPerCylinder);
            printf("Sectors:   %zi\n\n", info.sectorsPerTrack);
            printf("Sector Size: %ziB\n", info.bytesPerSector);
            printf("Disk Size:   %ziKB\n", info.physicalSize / 1024);
            break;

        default:
            break;
    }

    dd_close_disk(disk, 0);

    return 0;
}
