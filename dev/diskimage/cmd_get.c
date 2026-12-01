//
//  cmd_get.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
#include <dd/dd.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/errno.h>

#define ADDR_FMT "%.8zx"

static void print_hex_line(size_t addr, const uint8_t* buf, size_t nbytes, size_t ncolumns)
{
    static const char* digits = "0123456789abcdef";
    char tmp[3] = "00 ";

    printf(ADDR_FMT"   ", addr);

    for (size_t i = 0; i < nbytes; i++) {
        tmp[0] = digits[buf[i] >> 4];
        tmp[1] = digits[buf[i] & 0x0f];
        fwrite(tmp, 1, 3, stdout);
    }
    for (size_t i = nbytes; i < ncolumns; i++) {
        fwrite("   ", 1, 3, stdout);
    }
    
    fwrite("  ", 1, 2, stdout);
    for (size_t i = 0; i < nbytes; i++) {
        fputc(isprint(buf[i]) ? buf[i] : '.', stdout);
    }
    for (size_t i = nbytes; i < ncolumns; i++) {
        fputc(' ', stdout);
    }
}

static void print_hex_buffer(const uint8_t* _Nonnull buf, size_t bufSize)
{
    const size_t ncolumns = 16;
    size_t addr = 0;
    
    while (addr < bufSize) {
        const size_t nleft = bufSize - addr;
        const size_t nbytes = (nleft >= ncolumns) ? ncolumns : nleft;

        print_hex_line(addr, buf, nbytes, ncolumns);
        addr += ncolumns;
        buf += ncolumns;
        fputc('\n', stdout);
    }
}

static void print_binary_buffer(const uint8_t* _Nonnull buf, size_t bufSize)
{
    fwrite(buf, 1, bufSize, stdout);
}

static int print_disk_slice(dd_disk_t disk, const dd_disk_info_t* _Nonnull info, di_addr_t* _Nonnull addr, size_t sectorCount, bool isHex)
{
    decl_try_err();
    size_t lba;
    dd_block_t blk;

    err = di_lba_from_disk_addr(&lba, info, addr);
    if (err != EOK) {
        errno = err;
        return -1;
    }

    if (dd_map_block(disk, lba, DDM_RDONLY, &blk) < 0) {
        return -1;
    }

    if (isHex) {
        print_hex_buffer(blk.data, info->bytesPerSector * sectorCount);
    }
    else {
        print_binary_buffer(blk.data, info->bytesPerSector * sectorCount);
    }

    dd_unmap_block(disk, &blk, DDU_NONE);

    return 0;
}

errno_t cmd_get_disk_slice(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice, bool isHex)
{
    decl_try_err();
    dd_disk_info_t info;
    size_t sectorCount;
    
    err = di_describe_diskimage(dmgPath, &info);
    if (err != EOK) {
        return err;
    }

    switch (slice->type) {
        case di_slice_type_sector:
            sectorCount = 1;
            break;

        case di_slice_type_track:
            sectorCount = info.sectorsPerTrack;
            break;

        default:
            abort();
            break;
    }

    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY, NULL);
    if (disk == NULL) {
        return errno;
    }

    print_disk_slice(disk, &info, &slice->start, sectorCount, isHex);

    const int saved = errno;
    dd_close_disk(disk, 0);
    errno = saved;

    return errno;
}
