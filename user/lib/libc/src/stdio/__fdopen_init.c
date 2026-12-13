//
//  __fdopen_init.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <serena/file.h>

ssize_t __fd_read(__FD_FILE_Vars* _Nonnull self, void* buf, ssize_t nbytes)
{
    return fd_read(self->fd, buf, nbytes);
}

static ssize_t __fd_write(__FD_FILE_Vars* _Nonnull self, const void* buf, ssize_t nbytes)
{
    return fd_write(self->fd, buf, nbytes);
}

static long long __fd_seek(__FD_FILE_Vars* _Nonnull self, long long offset, int whence)
{
    const off_t r = fd_seek(self->fd, offset, whence);

    if (r >= 0ll) {
        return r;
    } else {
        return EOF;
    }
}

static int __fd_close(__FD_FILE_Vars* _Nonnull self)
{
    return (fd_close(self->fd) == 0) ? 0 : EOF;
}

const FILE_Callbacks __FILE_fd_callbacks = {
    (FILE_Read)__fd_read,
    (FILE_Write)__fd_write,
    (FILE_Seek)__fd_seek,
    (FILE_Close)__fd_close
};



int __fdopen_init(__FD_FILE* _Nonnull self, int fd, __FILE_Mode sm)
{
    // The descriptor must be valid and open
    const fd_flags_t flags = fd_flags(fd);

    if (flags == -1) {
        errno = EBADF;
        return EOF;
    }


    // Make sure that 'mode' lines up with what the descriptor can actually
    // do
    if (((sm & __kStreamMode_Read) != 0) && ((flags & O_RDONLY) == 0)) {
        errno = EINVAL;
        return EOF;
    }
    if (((sm & __kStreamMode_Write) != 0) && ((flags & O_WRONLY) == 0)) {
        errno = EINVAL;
        return EOF;
    }

    // POSIX only requires that the access mode lines up. Append mode is a
    // status flag. Turn it on if the stream should append and the descriptor
    // doesn't do it yet.
    if (((sm & __kStreamMode_Append) != 0) && ((flags & O_APPEND) == 0)) {
        if (fd_setflags(fd, FD_FOP_ADD, O_APPEND) == -1) {
            return EOF;
        }
    }


    self->v.fd = fd;
    return __fopen_init((FILE*)self, &self->v, &__FILE_fd_callbacks, sm);
}
