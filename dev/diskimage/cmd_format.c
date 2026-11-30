//
//  cmd_format.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/18/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>


errno_t cmd_format(const char* _Nonnull path, const char* _Nonnull fsType, const char* _Nonnull label, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, bool bQuick)
{
    const int flags = (bQuick) ? DDF_QUICK : 0;
    dd_disk_t disk = dd_open_disk(path, DDO_RDWR, NULL);

    if (disk == NULL) {
        return errno;
    }

    const int failed = dd_format_disk(disk, fsType, label, rootDirPerms, rootDirUid, rootDirGid, flags);
    dd_close_disk(disk, (!failed) ? DDC_SYNC : 0);

    return errno;
}
