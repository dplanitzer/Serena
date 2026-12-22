// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <stdio.h>


int cmd_geometry(const char* _Nonnull dmgPath)
{
    char fmt_buf[DI_BYTE_SIZE_BUFFER_SIZE];
    dd_disk_info_t info;
    const char* formatName;

    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY, NULL);
    if (disk == NULL) {
        return -1;
    }

    dd_disk_info(disk, &info);

    switch (info.format) {
        case DD_FORMAT_AMIGA_DD:    formatName = "Amiga DD Floppy Disk"; break;
        case DD_FORMAT_AMIGA_HD:    formatName = "Amiga HD Floppy Disk"; break;
        case DD_FORMAT_SERENA:      formatName = "Serena Disk Image"; break;
        default:                    formatName = "Unknown"; break;
    }

    printf("Type: %s\n\n", formatName);

    switch (info.format) {
        case DD_FORMAT_SERENA:
            printf("Logical Size:   %zu Blocks\n", info.sectorsPerTrack);
            printf("Physical Size:  %zu Blocks\n\n", info.physicalSize / info.bytesPerSector);
            printf("Sector Size:    %zuB\n", info.bytesPerSector);
            printf("Disk Capacity:  %s\n", di_byte_size(info.physicalSize, fmt_buf));
            break;

        case DD_FORMAT_AMIGA_DD:
        case DD_FORMAT_AMIGA_HD:
            printf("Cylinders:     %zu\n", info.cylindersPerDisk);
            printf("Heads:         %zu\n", info.headsPerCylinder);
            printf("Sectors/Track: %zu\n", info.sectorsPerTrack);
            printf("Sectors/Disk:  %zu\n\n", info.sectorsPerTrack * info.cylindersPerDisk * info.headsPerCylinder);
            printf("Sector Size:   %zuB\n", info.bytesPerSector);
            printf("Disk Capacity: %s\n", di_byte_size(info.physicalSize, fmt_buf));
            break;

        default:
            break;
    }

    dd_close_disk(disk, 0);

    return 0;
}
