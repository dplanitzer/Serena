//
//  cmd_format.c
//  cmd/disk
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "cmds.h"
#include "sefs_init.h"
#include <errno.h>
#include <flowterm.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>
#include <serena/disk.h>
#include <serena/fd.h>
#include <kpi/sefs_format.h>


static errno_t block_write(intptr_t fd, const void* _Nonnull buf, blkno_t blockAddr, size_t blockSize)
{
    // Note that sefs_init() writes the blocks in ascending order starting at
    // block #0 and thus 'blockAddr' always matches the current file position
    if (fwrite(buf, blockSize, 1, (FILE*)fd) == 1) {
        return EOK;
    }
    else {
        return errno;
    }
}

static int wipe_disk(int ioc, const disk_info_t* _Nonnull ip)
{
    const size_t trackCount = ip->cylinders * ip->heads;
    bool didShowProgress = false;
    int r = 0;
    
    ft_cursor(FT_OFF);
    ft_flush();

    // Try format_disk() first
    if (fd_cntl(ioc, IOCMD_DISK_FORMAT, 0) != 0) {
        if (errno == ENOTSUP) {
            // Try formatting individual tracks next
            errno = 0;
            
            r = (fd_seek(ioc, 0ll, SEEK_SET) < 0) ? -1 : 0;
            didShowProgress = (r == 0 && trackCount > 0);

            for (size_t t = 0; r == 0 && t < trackCount; t++) {
                printf("Formatting track: %u of %u\r", (unsigned)(t + 1), (unsigned)trackCount);
                ft_flush();
        
                r = fd_cntl(ioc, IOCMD_DISK_FORMAT_TRACK, 0);
            }
        }
        else {
            r = -1;
        }
    }

    const errno_t saved_err = errno;
    if (didShowProgress) {
        // Move past the progress line
        putchar('\n');
    }
    ft_cursor(FT_ON);
    ft_flush();
    errno = saved_err;

    return (r == 0) ? 0 : -1;
}

int cmd_format(bool bQuick, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, const char* _Nonnull label, const char* _Nonnull diskPath)
{
    FILE* fp = fopen(diskPath, "r+");
    disk_info_t info;
    int r = 0;

    if (fp == NULL) {
        return -1;
    }

    const int fd = fileno(fp);
    setbuf(fp, NULL);

    if (fd_cntl(fd, IOCMD_DISK_SENSE) != 0 || fd_cntl(fd, IOCMD_DISK_MEDIA, &info) != 0) {
        r = -1;
    }

    if (r == 0 && !bQuick) {
        r = wipe_disk(fd, &info);
        if (r == 0 && fd_seek(fd, 0ll, SEEK_SET) < 0) {
            r = -1;
        }
    }

    // The kernel can only mount a disk whose sector size divides the block
    // size. A block then covers 'kSFSBlockSize / sectorSize' sectors.
    if (r == 0 && (info.sectorSize == 0 || info.sectorSize > kSFSBlockSize || (kSFSBlockSize % info.sectorSize) != 0)) {
        errno = ENOTSUP;
        r = -1;
    }

    if (r == 0) {
        nanotime_t now;

        // XXX consider switching to the clock API for more precision
        now.tv_sec = time(NULL);
        now.tv_nsec = 0;

        puts("Initializing filesystem...");
        const errno_t err = sefs_init((intptr_t)fp, block_write, info.sectorsPerDisk / (kSFSBlockSize / info.sectorSize), kSFSBlockSize, &now, rootDirUid, rootDirGid, rootDirPerms, label);
        if (err != EOK) {
            errno = err;
            r = -1;
        }
    }

    if (r == 0) {
        r = (fclose(fp) == 0) ? 0 : -1;
    }
    else {
        const errno_t saved_err = errno;
        fclose(fp);
        errno = saved_err;
    }

    if (r == 0) {
        puts("Done");
    }

    return r;
}
