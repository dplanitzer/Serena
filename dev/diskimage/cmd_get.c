//
//  cmd_get.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "diskimage.h"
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

static errno_t print_disk_slice(const char* _Nonnull dmgPath, const dd_disk_info_t* _Nonnull info, di_addr_t* _Nonnull addr, size_t sectorCount, bool isHex)
{
    decl_try_err();
    FILE* fp = NULL;
    uint8_t* buf = NULL;
    size_t lba;

    try(di_lba_from_disk_addr(&lba, info, addr));
    try_null(fp, fopen(dmgPath, "rb"), errno);
    try_null(buf, malloc(info->bytesPerSector * sectorCount), ENOMEM);
    fseek(fp, info->physicalOffset + info->bytesPerSector * lba, SEEK_SET);

    if (fread(buf, info->bytesPerSector, sectorCount, fp) != sectorCount) {
        throw(EIO);
    }

    if (isHex) {
        print_hex_buffer(buf, info->bytesPerSector * sectorCount);
    }
    else {
        print_binary_buffer(buf, info->bytesPerSector * sectorCount);
    }

catch:
    if (fp) {
        fclose(fp);
    }
    free(buf);

    return err;
}

errno_t cmd_get_disk_slice(const char* _Nonnull dmgPath, di_slice_t* _Nonnull slice, bool isHex)
{
    decl_try_err();
    dd_disk_info_t info;
    size_t sectorCount;
    
    err = di_describe_diskimage(dmgPath, &info);
    if (err == EOK) { 
        switch (slice->type) {
            case di_slice_type_empty:
                break;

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

        err = print_disk_slice(dmgPath, &info, &slice->start, sectorCount, isHex);
    }
    return err;
}
