// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif


// Must be a multiple of DI_HEX_COLUMNS
#define TYPE_BUF_SIZE   4096
static uint8_t g_type_buf[TYPE_BUF_SIZE];


// Reads until 'g_type_buf' is full or the end of the file is reached. This
// guarantees that only the last line of a hex dump may be a partial line.
static ssize_t fill_buffer(dd_fd_t _Nonnull fd)
{
    size_t n = 0;

    while (n < sizeof(g_type_buf)) {
        const ssize_t nread = dd_read(fd, &g_type_buf[n], sizeof(g_type_buf) - n);

        if (nread < 0) {
            return -1;
        }
        if (nread == 0) {
            break;
        }
        n += nread;
    }

    return (ssize_t)n;
}

static int type_file(dd_fd_t _Nonnull fd, bool isHex, bool isRaw)
{
    size_t addr = 0;
    uint8_t lastCh = '\n';

    for (;;) {
        const ssize_t nread = fill_buffer(fd);

        if (nread < 0) {
            return -1;
        }
        if (nread == 0) {
            break;
        }

        if (isHex) {
            di_print_hex_buffer(g_type_buf, nread, addr);
        }
        else {
            fwrite(g_type_buf, 1, nread, stdout);
            lastCh = g_type_buf[nread - 1];
        }
        if (ferror(stdout)) {
            break;
        }

        addr += nread;
    }

    // Make sure that the output ends with a newline unless the user wants the
    // unmodified file contents
    if (!isRaw && lastCh != '\n') {
        fputc('\n', stdout);
    }

    if (fflush(stdout) != 0 || ferror(stdout)) {
        errno = EIO;
        return -1;
    }

    return 0;
}

static int do_type(dd_disk_t _Nonnull disk, const char* _Nonnull path, bool isHex, bool isRaw)
{
    if (dd_validate_path(path) < 0) {
        return -1;
    }

    dd_fd_t fd = dd_open(disk, path, DDO_RDONLY);
    if (fd == NULL) {
        return -1;
    }

#ifdef _WIN32
    // The file contents must not go through the CR/LF translation of a text mode stdout
    if (!isHex) {
        _setmode(_fileno(stdout), _O_BINARY);
    }
#endif

    const int r = type_file(fd, isHex, isRaw);
    const int saved = errno;
    dd_close(fd);
    errno = saved;

    return r;
}

int cmd_type(const char* _Nonnull dmgPath, const char* _Nonnull path, bool isHex, bool isRaw)
{
    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY|DDO_MOUNT, NULL);
    if (disk == NULL) {
        return -1;
    }

    const int r = do_type(disk, path, isHex, isRaw);
    if (r < 0) {
        di_note_error_path(path);
    }

    const int saved = errno;
    dd_close_disk(disk, 0);
    errno = saved;

    return r;
}
