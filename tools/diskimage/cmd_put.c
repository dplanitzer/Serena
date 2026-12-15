//
//  cmd_put.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif


static int replace_disk_slice(dd_disk_t disk, const dd_disk_info_t* _Nonnull info, size_t lba, size_t sectorCount)
{
    for (size_t i = 0; i < sectorCount; i++) {
        dd_block_t blk;

        if (dd_map_block(disk, lba + i, DDM_REPLACE, &blk) < 0) {
            return -1;
        }

        const size_t nBytesRead = fread(blk.data, 1, info->bytesPerSector, stdin);
        if (nBytesRead < info->bytesPerSector) {
            dd_unmap_block(disk, &blk, DDU_NONE);

            if (ferror(stdin)) {
                errno = EIO;
                return -1;
            }

            // The disk image is closed without a sync and is thus left unchanged
            fatal("not enough input data: expected %zu bytes", sectorCount * info->bytesPerSector);
            /* NOT REACHED */
        }

        if (dd_unmap_block(disk, &blk, DDU_SYNC) < 0) {
            return -1;
        }
    }

    return 0;
}

int cmd_put(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice)
{
    dd_disk_info_t info;
    size_t lba, sectorCount;
    int r = -1;
    
    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDWR, NULL);
    if (disk == NULL) {
        return -1;
    }

#ifdef _WIN32
    // Binary data must not go through the CR/LF translation of a text mode stdin
    _setmode(_fileno(stdin), _O_BINARY);
#endif

    dd_disk_info(disk, &info);
    if (di_slice_extent(&info, slice, &lba, &sectorCount) == 0) {
        r = replace_disk_slice(disk, &info, lba, sectorCount);
    }

    // Only write the disk image back if all sectors were replaced
    const int r2 = dd_close_disk(disk, (r == 0) ? DDC_SYNC : 0);
    if (r == 0) {
        r = r2;
    }

    return r;
}
