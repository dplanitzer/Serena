//
//  cmd_create.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/19/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>


errno_t cmd_create(const char* _Nonnull path, const dd_disk_params_t* _Nonnull params, bool bOverrideExisting)
{
    const int flags = (bOverrideExisting) ? DD_OVERRIDE_EXISTING : 0;
    dd_disk_t disk = dd_create_disk(path, params, flags);

    if (disk) {
        dd_wipe_disk(disk);
        dd_close_disk(disk, DD_USYNC);
    }

    return errno;
}
