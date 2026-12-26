// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <string.h>
#include <ext/stdlib.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/tty.h>


#define TTY_PREFIX      "/tty/"
#define TTY_PREFIX_LEN  (sizeof(TTY_PREFIX) - 1)

int tty_create(char* _Nonnull buf, size_t bufsiz, fs_perms_t perms)
{
    char digits[__INT_MAX_BASE_10_DIGITS + 2];     // sign and trailing '\0'
    int num;

    if (bufsiz < 1) {
        errno = ERANGE;
        return -1;
    }
    *buf = '\0';


    const int fd = fs_open(NULL, "/tty/new", O_RDWR);
    if (fd < 0) {
        return -1;
    }

    if (fd_cntl(fd, IOCMD_TTY_NUMBER, &num) != 0) {
        const int saved_err = errno;

        (void)fd_close(fd);
        errno = saved_err;
        return -1;
    }


    itoa(num, digits, 10);
    const size_t len = strlen(digits);

    if (TTY_PREFIX_LEN + len + 1 > bufsiz) {
        (void)fd_close(fd);
        errno = ERANGE;
        return -1;
    }

    memcpy(buf, TTY_PREFIX, TTY_PREFIX_LEN);
    memcpy(&buf[TTY_PREFIX_LEN], digits, len + 1);

    // The kernel creates the terminal with TTY_DFLT_PERMS
    if (perms != TTY_DFLT_PERMS && fs_setperms(NULL, buf, perms) != 0) {
        const int saved_err = errno;

        (void)fd_close(fd);
        *buf = '\0';
        errno = saved_err;
        return -1;
    }

    return fd;
}
