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
#include <ext/errno.h>

errno_t cmd_diff_disks(const char* _Nonnull dmgPath1, const char* _Nonnull dmgPath2)
{
    decl_try_err();
    dd_disk_t disk1, disk2;
    dd_disk_info_t info1, info2;
    dd_block_t blk1, blk2;
    size_t sectorCount = 0;

    err = di_describe_diskimage(dmgPath1, &info1);
    if (err != EOK) {
        return err;
    }

    err = di_describe_diskimage(dmgPath2, &info2);
    if (err != EOK) {
        return err;
    }

    if (info1.format != info2.format) {
        printf("Disk image types differ\n");
        return EOK;
    }

    if (info1.bytesPerSector != info2.bytesPerSector || info1.physicalSize != info2.physicalSize) {
        printf("Disk image sizes differ\n");
        return EOK;
    }


    disk1 = dd_open_disk(dmgPath1, DDO_RDONLY, NULL);
    if (disk1 == NULL) {
        return errno;
    }
    disk2 = dd_open_disk(dmgPath2, DDO_RDONLY, NULL);
    if (disk2 == NULL) {
        dd_close_disk(disk1, 0);
        return errno;
    }


    sectorCount = info1.cylindersPerDisk * info1.headsPerCylinder * info1.sectorsPerTrack;
    for (blkno_t lba = 0; lba < sectorCount; lba++) {
        if (dd_map_block(disk1, lba, DDM_RDONLY, &blk1) < 0) {
            break;
        }
        if (dd_map_block(disk2, lba, DDM_RDONLY, &blk2) < 0) {
            break;
        }

        if (memcmp(blk1.data, blk2.data, info1.bytesPerSector)) {
            size_t c, h, s;

            di_chs_from_lba(&c, &h, &s, &info1, lba);
            printf("%zi - %zi:%zi:%zi\n", lba, c, h, s);
        }
    }

    const int saved = errno;
    dd_close_disk(disk2, 0);
    dd_close_disk(disk1, 0);
    errno = saved;

    return errno;
}
