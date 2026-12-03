//
//  hd.c
//  diskimage
//
//  Created by Dietmar Planitzer on 11/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "hd_path.h"
#include <errno.h>
#include <string.h>

int hd_validate_path(const char* path)
{
    const size_t len = strlen(path);

    if (len == 0) {
        errno = EINVAL;
        return -1;
    }
    if (len > HD_PATH_MAX-1) {
        errno = ENAMETOOLONG;
        return -1;
    }

    return 0;
}
