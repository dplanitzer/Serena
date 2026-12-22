// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <errno.h>
#include <stdio.h>


static int print_info(dd_disk_t _Nonnull disk)
{
    dd_fs_info_t info;
    char label[DD_LABEL_BUFFER_SIZE];
    char fmt_buf[DI_BYTE_SIZE_BUFFER_SIZE];

    if (dd_fs_info(disk, &info) < 0) {
        return -1;
    }
    if (dd_label(disk, label, sizeof(label)) < 0) {
        return -1;
    }

    const uint64_t size = (uint64_t)info.blockCount * (uint64_t)info.blockSize;
    const uint64_t used = (uint64_t)info.usedBlockCount * (uint64_t)info.blockSize;
    // Same calculation as the Serena 'disk info' command
    const unsigned fullPerc = (info.blockCount > 0) ? (unsigned)((uint64_t)info.usedBlockCount * 100ull / (uint64_t)info.blockCount) : 0;

    printf("Disk Capacity: %s\n", di_byte_size(size, fmt_buf));
    printf("Used:          %s\n", di_byte_size(used, fmt_buf));
    printf("Free:          %s\n", di_byte_size(size - used, fmt_buf));
    printf("Full:          %u%%\n", fullPerc);
    printf("Status:        %s\n", (info.isReadOnly) ? "Read Only" : "Read/Write");
    printf("FS Type:       %s\n", info.type);
    printf("Label:         \"%s\"\n", label);

    return 0;
}

int cmd_info(const char* _Nonnull dmgPath)
{
    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY|DDO_MOUNT, NULL);
    if (disk == NULL) {
        return -1;
    }

    const int r = print_info(disk);
    const int saved = errno;
    dd_close_disk(disk, 0);
    errno = saved;

    return r;
}
