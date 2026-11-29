//
//  cmd_put.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/errno.h>

static errno_t replace_disk_slice(const char* _Nonnull dmgPath, const dd_disk_info_t* _Nonnull info, di_addr_t* _Nonnull addr, size_t sectorCount)
{
    decl_try_err();
    FILE* fp = NULL;
    char* buf = NULL;
    size_t lba;

    try(di_lba_from_disk_addr(&lba, info, addr));
    try_null(fp, fopen(dmgPath, "rb"), errno);
    try_null(buf, malloc(info->bytesPerSector * sectorCount), ENOMEM);
    fseek(fp, info->physicalOffset + info->bytesPerSector * lba, SEEK_SET);

    if (fread(buf, info->bytesPerSector, sectorCount, stdin) != sectorCount) {
        throw(EIO);
    }

    if (fwrite(buf, info->bytesPerSector, sectorCount, fp) != sectorCount) {
        throw(EIO);
    }
    if (fflush(fp) != 0) {
        throw(EIO);
    }

catch:
    if (fp) {
        fclose(fp);
    }
    free(buf);

    return err;
}

errno_t cmd_put_disk_slice(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice)
{
    decl_try_err();
    dd_disk_info_t info;
    size_t sectorCount;
    
    err = di_describe_diskimage(dmgPath, &info);
    if (err == EOK) {
        switch (slice->type) {
            case di_slice_type_empty:
                break;

            case di_slice_type_sector:
                sectorCount = 1;
                break;

            case di_slice_type_track:
                sectorCount = info.sectorsPerTrack;
                break;

            default:
                abort();
                break;
        }

        err = replace_disk_slice(dmgPath, &info, &slice->start, sectorCount);
    }
    return err;
}
