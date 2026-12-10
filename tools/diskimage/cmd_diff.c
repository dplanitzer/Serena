//
//  cmd_diff.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>
#include <stdio.h>
#include <string.h>


int cmd_diff(const char* _Nonnull dmgPath1, const char* _Nonnull dmgPath2)
{
    dd_disk_t disk1, disk2;
    dd_disk_info_t info1, info2;
    dd_block_t blk1, blk2;
    int r = 0;

    disk1 = dd_open_disk(dmgPath1, DDO_RDONLY, NULL);
    if (disk1 == NULL) {
        return -1;
    }
    disk2 = dd_open_disk(dmgPath2, DDO_RDONLY, NULL);
    if (disk2 == NULL) {
        dd_close_disk(disk1, 0);
        return -1;
    }


    dd_disk_info(disk1, &info1);
    dd_disk_info(disk2, &info2);

    if (info1.format == info2.format
        && info1.bytesPerSector == info2.bytesPerSector
        && info1.physicalSize == info2.physicalSize) {
        const blkno_t sectorCount = info1.cylindersPerDisk * info1.headsPerCylinder * info1.sectorsPerTrack;
        
        for (blkno_t lba = 0; lba < sectorCount; lba++) {
            r = dd_map_block(disk1, lba, DDM_RDONLY, &blk1);
            if (r < 0) {
                break;
            }

            r = dd_map_block(disk2, lba, DDM_RDONLY, &blk2);
            if (r < 0) {
                break;
            }

            if (memcmp(blk1.data, blk2.data, info1.bytesPerSector)) {
                di_chs_t chs;

                di_chs_from_lba(&chs, &info1, lba);
                printf("%zi - %zi:%zi:%zi\n", lba, chs.cylinder, chs.head, chs.sector);
            }
        }
    }
    else {
        if (info1.format != info2.format) {
            printf("Disk image types differ\n");
        }
        else if (info1.bytesPerSector != info2.bytesPerSector || info1.physicalSize != info2.physicalSize) {
            printf("Disk image sizes differ\n");
        }
    }

    dd_close_disk(disk2, 0);
    dd_close_disk(disk1, 0);

    return r;
}
