//
//  cmd_put.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/errno.h>

static int replace_disk_slice(dd_disk_t disk, const dd_disk_info_t* _Nonnull info, di_addr_t* _Nonnull addr, size_t sectorCount)
{
    decl_try_err();
    size_t lba;
    dd_block_t blk;

    err = di_lba_from_disk_addr(&lba, info, addr);
    if (err != EOK) {
        errno = err;
        return -1;
    }

    if (dd_map_block(disk, lba, DDM_REPLACE, &blk) < 0) {
        return -1;
    }

    const size_t r = fread(blk.data, info->bytesPerSector, sectorCount, stdin);
    dd_unmap_block(disk, &blk, DDU_NONE);

    return (r == sectorCount) ? 0 : -1;
}

errno_t cmd_put_disk_slice(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice)
{
    decl_try_err();
    dd_disk_info_t info;
    size_t sectorCount;
    
    err = di_describe_diskimage(dmgPath, &info);
    if (err != EOK) {
        return err;
    }

    switch (slice->type) {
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


    dd_disk_t disk = dd_open_disk(dmgPath, DDO_WRONLY, NULL);
    if (disk == NULL) {
        return errno;
    }

    replace_disk_slice(disk, &info, &slice->start, sectorCount);

    const int saved = errno;
    dd_close_disk(disk, 0);
    errno = saved;

    return errno;
}
