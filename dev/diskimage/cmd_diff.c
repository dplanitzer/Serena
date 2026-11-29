//
//  cmd_diff.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <stdio.h>
#include <string.h>
#include <ext/errno.h>

errno_t cmd_diff_disks(const char* _Nonnull dmgPath1, const char* _Nonnull dmgPath2)
{
    decl_try_err();
    dd_disk_info_t info1, info2;
    FILE* fp1 = NULL;
    FILE* fp2 = NULL;
    char* buf1 = NULL;
    char* buf2 = NULL;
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

    try_null(fp1, fopen(dmgPath1, "rb"), errno);
    try_null(fp2, fopen(dmgPath2, "rb"), errno);

    try_null(buf1, malloc(info1.bytesPerSector), ENOMEM);
    try_null(buf2, malloc(info2.bytesPerSector), ENOMEM);

    sectorCount = info1.cylindersPerDisk * info1.headsPerCylinder * info1.sectorsPerTrack;
    for (size_t lba = 0; lba < sectorCount; lba++) {
        if (fread(buf1, info1.bytesPerSector, 1, fp1) < 1) {
            throw(EIO);
        }
        if (fread(buf2, info2.bytesPerSector, 1, fp2) < 1) {
            throw(EIO);
        }

        if (memcmp(buf1, buf2, info1.bytesPerSector)) {
            size_t c, h, s;

            di_chs_from_lba(&c, &h, &s, &info1, lba);
            printf("%zi - %zi:%zi:%zi\n", lba, c, h, s);
        }
    }

catch:
    if (fp1) {
        fclose(fp1);
    }
    free(buf1);

    if (fp2) {
        fclose(fp2);
    }
    free(buf2);

    return err;
}
