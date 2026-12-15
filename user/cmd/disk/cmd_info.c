//
//  cmd_info.c
//  cmd/disk
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "cmds.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <serena/filesystem.h>


static int print_reg_info(const fs_basic_info_t* _Nonnull info)
{
    const uint64_t size = (uint64_t)info->capacity * (uint64_t)info->blockSize;
    // XXX round up to the next %
    const unsigned fullPerc = (info->capacity > 0) ? (unsigned)((uint64_t)info->count * 100ull / (uint64_t)info->capacity) : 0;
    const char* status;
    char diskName[32];
    char volLabel[64];

    if (fs_property(info->fsid, FS_PROP_DISKPATH, diskName, sizeof(diskName)) != 0) {
        return -1;
    }
    if (fs_property(info->fsid, FS_PROP_LABEL, volLabel, sizeof(volLabel)) != 0) {
        return -1;
    }


    if ((info->flags & FS_FLAG_READ_ONLY) == FS_FLAG_READ_ONLY) {
        status = "Read Only";
    }
    else {
        status = "Read/Write";
    }


    // XX formatting
    puts("Disk ID Size   Used   Free Full Status Type Name");
    printf("%s %u %lluK %zu %zu %u%% %s %s %s\n", diskName, info->fsid, size / 1024ull, info->count, info->capacity - info->count, fullPerc, status, info->type, volLabel);

    return 0;
}

static int print_cat_info(const fs_basic_info_t* _Nonnull info)
{
    char catName[32];

    if (fs_property(info->fsid, FS_PROP_CATALOG, catName, sizeof(catName)) != 0) {
        return -1;
    }

    puts("Catalog ID");
    printf("%s       %u\n", catName, info->fsid);

    return 0;
}

int cmd_info(const char* _Nonnull path)
{
    fs_basic_info_t info;
    fsid_t fsid;

    if (get_fsid(path, &fsid) != 0) {
        return -1;
    }
    if (fs_info(fsid, FS_INFO_BASIC, &info) != 0) {
        return -1;
    }

    if ((info.flags & FS_FLAG_CATALOG) == FS_FLAG_CATALOG) {
        return print_cat_info(&info);
    }
    else {
        return print_reg_info(&info);
    }
}
