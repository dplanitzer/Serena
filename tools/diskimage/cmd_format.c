// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <hd/hd.h>
#include <errno.h>
#include <machine/amiga/bootblock.h>


// Reads the boot block file at 'path' into 'buf'. Returns the size of the file or
// 'bufSize' + 1 if it is bigger than the buffer. Returns -1 on failure.
static int read_boot_block(const char* _Nonnull path, uint8_t* _Nonnull buf, size_t bufSize)
{
    FILE* fp = hd_fopen(path, "rb");
    if (fp == NULL) {
        return -1;
    }

    size_t size = fread(buf, 1, bufSize, fp);
    if (size == bufSize && fgetc(fp) != EOF) {
        size++;
    }

    const int saved = errno;
    const bool failed = ferror(fp) != 0;
    fclose(fp);
    errno = saved;

    return (failed) ? -1 : (int)size;
}

int cmd_format(const char* _Nonnull path, const char* _Nonnull fsType, const char* _Nonnull label, const char* _Nonnull bootBlockPath, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, bool bQuick)
{
    const int flags = (bQuick) ? DDF_QUICK : 0;
    const bool hasBootBlock = *bootBlockPath != '\0';
    uint8_t bootBlock[AMI_BOOTBLOCK_SIZE];
    int bootBlockSize = 0;

    if (hasBootBlock) {
        bootBlockSize = read_boot_block(bootBlockPath, bootBlock, sizeof(bootBlock));

        if (bootBlockSize < 0) {
            di_note_error_path(bootBlockPath);
            return -1;
        }
    }

    dd_disk_t disk = dd_open_disk(path, DDO_RDWR, NULL);

    if (disk == NULL) {
        return -1;
    }

    int r = dd_format_disk(disk, fsType, label, rootDirPerms, rootDirUid, rootDirGid, flags);
    if (r == 0 && hasBootBlock) {
        r = dd_write_boot_block(disk, bootBlock, bootBlockSize);
        if (r < 0) {
            di_note_error_path(bootBlockPath);
        }
    }

    return di_commit_disk(disk, path, r);
}
