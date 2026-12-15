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
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif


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

// 'baseAddr' is the address of the first byte of 'buf' in the hex dump
static void print_hex_buffer(const uint8_t* _Nonnull buf, size_t bufSize, size_t baseAddr)
{
    const size_t ncolumns = 16;
    size_t addr = 0;
    
    while (addr < bufSize) {
        const size_t nleft = bufSize - addr;
        const size_t nbytes = (nleft >= ncolumns) ? ncolumns : nleft;

        print_hex_line(baseAddr + addr, buf, nbytes, ncolumns);
        addr += ncolumns;
        buf += ncolumns;
        fputc('\n', stdout);
    }
}

static void print_binary_buffer(const uint8_t* _Nonnull buf, size_t bufSize)
{
    fwrite(buf, 1, bufSize, stdout);
}

static int print_disk_slice(dd_disk_t disk, const dd_disk_info_t* _Nonnull info, size_t lba, size_t sectorCount, bool isHex)
{
    for (size_t i = 0; i < sectorCount; i++) {
        dd_block_t blk;

        if (dd_map_block(disk, lba + i, DDM_RDONLY, &blk) < 0) {
            return -1;
        }

        if (isHex) {
            print_hex_buffer(blk.data, info->bytesPerSector, i * info->bytesPerSector);
        }
        else {
            print_binary_buffer(blk.data, info->bytesPerSector);
        }

        dd_unmap_block(disk, &blk, DDU_NONE);
    }

    if (fflush(stdout) != 0 || ferror(stdout)) {
        errno = EIO;
        return -1;
    }

    return 0;
}

int cmd_get(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice, bool isHex)
{
    dd_disk_info_t info;
    size_t lba, sectorCount;
    int r = -1;
    
    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY, NULL);
    if (disk == NULL) {
        return -1;
    }

#ifdef _WIN32
    // Binary data must not go through the CR/LF translation of a text mode stdout
    if (!isHex) {
        _setmode(_fileno(stdout), _O_BINARY);
    }
#endif

    dd_disk_info(disk, &info);
    if (di_slice_extent(&info, slice, &lba, &sectorCount) == 0) {
        r = print_disk_slice(disk, &info, lba, sectorCount, isHex);
    }
    dd_close_disk(disk, 0);

    return r;
}
