// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "cmds.h"
#include <errno.h>
#include <stdbool.h>
#include <ext/stdio.h>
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
        // Works even if the disk is mounted
        const int fd = fs_open(NULL, path, O_INFONLY);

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


    if (r == 0) {
        char cylBuf[12], headsBuf[12], sptBuf[12], spdBuf[12];
        char sectorSizeBuf[FMT_BYTE_SIZE_BUFFER_SIZE];

        siprintf(cylBuf, "%zu", di.cylinders);
        siprintf(headsBuf, "%zu", di.heads);
        siprintf(sptBuf, "%zu", di.sectorsPerTrack);
        siprintf(spdBuf, "%zu", di.sectorsPerDisk);

        const char* labels[] = {
            "Disk", "Cylinders", "Heads", "Sectors/Track", "Sectors/Disk", "Sector Size"
        };
        const char* values[] = {
            path, cylBuf, headsBuf, sptBuf, spdBuf, fmt_byte_size(di.sectorSize, sectorSizeBuf)
        };

        print_table(labels, values, sizeof(labels) / sizeof(labels[0]));
    }
    else if (errno == ENOMEDIUM || errno == EDISKCHANGE) {
        // A drive that is in use and has lost its disk continues to return ENOMEDIUM
        // even if there is a new disk in it. So we can't tell whether it is empty
        const char* status = (errno == ENOMEDIUM) ? "no disk in drive, or the disk was removed while in use" : "disk was changed while in use";
        const char* labels[] = { "Disk", "Status" };
        const char* values[] = { path, status };

        print_table(labels, values, sizeof(labels) / sizeof(labels[0]));
    }
    else {
        return -1;
    }

    return 0;
}
