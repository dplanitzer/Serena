// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <stddef.h>
#include <stdlib.h>
#include <errno.h>
#include <serena/_syscall.h>
#include <serena/fd.h>
#include <__readdir.h>


dir_t _Nullable fs_open_directory(dir_t _Nullable wd, const char* _Nonnull path)
{
    dir_t dir = malloc(sizeof(struct _fs_dir));

    if (dir) {
        dir->fd = (int)_syscall2(SC_fs_open_directory, (wd) ? _dir_fd(wd) : FD_CWD, path);
        if (dir->fd < 0) {
            free(dir);
            return NULL;
        }

        dir->nextEntryToRead = dir->entbuf;
        dir->endOfBuffer = dir->entbuf;
    }
    return dir;
}

int dir_close(dir_t _Nullable dir)
{
    int r = 0;

    if (dir) {
        r = _syscall1(SC_fd_close, dir->fd);
        free(dir);
    }
    return r;
}

void dir_rewind(dir_t _Nonnull dir)
{
    (void)_syscall(SC_fd_seek, dir->fd, (off_t)0ll, NULL, SEEK_SET);
    dir->nextEntryToRead = dir->entbuf;
    dir->endOfBuffer = dir->entbuf;
}

int dir_next(dir_t _Nonnull dir, const dir_entry_t* _Nullable * _Nonnull pOutEntry)
{
    *pOutEntry = NULL;

    if (dir->nextEntryToRead >= dir->endOfBuffer) {
        const ssize_t nBytesRead = (ssize_t)_syscall3(SC_fd_read, dir->fd, dir->entbuf, sizeof(dir_entry_t) * __DIRENT_COUNT);

        if (nBytesRead < 0) {
            return -1;
        }
        if (nBytesRead == 0) {
            return 1;
        }

        dir->nextEntryToRead = dir->entbuf;
        dir->endOfBuffer = (dir_entry_t*) (((char*)dir->entbuf) + nBytesRead);
    }

    *pOutEntry = dir->nextEntryToRead;
    dir->nextEntryToRead++;

    return 0;
}
