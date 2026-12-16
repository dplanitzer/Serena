//
//  cmd_create.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/19/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>


int cmd_create(const char* _Nonnull path, const dd_disk_params_t* _Nonnull params, bool bOverrideExisting)
{
    const int flags = (bOverrideExisting) ? DDO_CREAT|DDO_TRUNC|DDO_RDWR : DDO_CREAT|DDO_TRUNC|DDO_EXCL|DDO_RDWR;
    dd_disk_t disk = dd_open_disk(path, flags, params);
    int r = -1;

    if (disk) {
        dd_wipe_disk(disk);
        r = dd_close_disk(disk, DDC_SYNC);
    }

    if (r != 0) {
        // Errors are about the disk image file: name it in the error message
        di_note_error_path(path);
    }
    return r;
}
