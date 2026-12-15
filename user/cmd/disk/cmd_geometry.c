//
//  cmd_geometry.c
//  cmd/disk
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "cmds.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <serena/disk.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/filesystem.h>


int cmd_geometry(const char* _Nonnull path)
{
    char buf[32];
    disk_info_t di;
    bool isRawDisk = false;
    int r;

    // An empty path selects the filesystem of the current working directory
    if (*path != '\0') {
        fs_attr_t attr;

        if (fs_attr(NULL, path, &attr) != 0) {
            return -1;
        }
        isRawDisk = (attr.file_type == FS_FTYPE_DEV);
    }

    if (isRawDisk) {
        const int fd = fs_open(NULL, path, O_RDONLY);

        if (fd < 0) {
            return -1;
        }

        r = fd_cntl(fd, IOCMD_DISK_MEDIA, &di);
        const int saved_err = errno;
        fd_close(fd);
        errno = saved_err;
    }
    else {
        fsid_t fsid;

        if (get_fsid(path, &fsid) != 0) {
            return -1;
        }

        if (fs_property(fsid, FS_PROP_DISKPATH, buf, sizeof(buf)) != 0) {
            return -1;
        }
        path = buf;

        r = fs_info(fsid, FS_INFO_DISK, &di);
    }


    // XX formatting
    if (r == 0) {
        puts("Disk Cylinders Heads Sectors/Track Sectors/Disk Sector Size");
        printf("%s  %zu  %zu  %zu  %zu  %zu\n", path, di.cylinders, di.heads, di.sectorsPerTrack, di.sectorsPerDisk, di.sectorSize);
    }
    else if (errno == ENOMEDIUM) {
        puts("Disk");
        printf("%s  no disk in drive\n", path);
    }
    else {
        return -1;
    }

    return 0;
}
