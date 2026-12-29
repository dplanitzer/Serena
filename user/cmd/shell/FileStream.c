// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "FileStream.h"
#include "Foreground.h"
#include "VM.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/fd.h>
#include <serena/file.h>


typedef struct FileStream {
    Stream                      super;
    VM* _Nonnull _Weak          vm;
    struct FileStream* _Nullable _Weak next;     // Next open stream of the VM
    char* _Nonnull              name;
    char* _Nonnull              path;
    int                         fd;
    fsid_t                      fsid;
    ino_t                       ino;
    char                        buffer[1024];
} FileStream;


static int FileStream_Close(Stream* _Nonnull stream, bool canRaise)
{
    FileStream* self = (FileStream*)stream;

    if (self->fd != -1) {
        FileStream** pp = &self->vm->fileStreams;

        while (*pp != self) {
            pp = &(*pp)->next;
        }
        *pp = self->next;

        (void)fd_close(self->fd);
        self->fd = -1;
    }

    return 0;
}

static int FileStream_Next(Stream* _Nonnull stream, Value* _Nonnull pOutPiece)
{
    FileStream* self = (FileStream*)stream;
    char* msg = NULL;

    if (Foreground_IsInterrupted()) {
        (void)FileStream_Close(stream, false);
        return EINTERRUPTED;
    }

    const ssize_t r = fd_read(self->fd, self->buffer, sizeof(self->buffer));
    if (r > 0) {
        Value_InitString(pOutPiece, self->buffer, (size_t)r, 0);
        return 0;
    }

    const int err = (r < 0) ? errno : 0;
    (void)FileStream_Close(stream, false);
    if (err == 0) {
        return 0;
    }

    (void)asiprintf(&msg, "%s: %s", self->path, shell_strerror(err));
    return VM_RaiseException(self->vm, self->name, msg, EXIT_FAILURE, false);
}

static void FileStream_Deinit(Stream* _Nonnull stream)
{
    FileStream* self = (FileStream*)stream;

    free(self->name);
    free(self->path);
}

static const StreamClass gFileStreamClass = {
    FileStream_Next,
    FileStream_Close,
    FileStream_Deinit
};


int FileStream_Create(struct VM* _Nonnull vm, const char* _Nonnull name, const char* _Nonnull path, Stream* _Nullable * _Nonnull pOutStream)
{
    fs_attr_t attr;
    const int fd = fs_open(NULL, path, O_RDONLY);

    *pOutStream = NULL;
    if (fd < 0) {
        return errno;
    }
    if (fd_attr(fd, &attr) < 0) {
        const int err = errno;

        (void)fd_close(fd);
        return err;
    }

    FileStream* self = malloc(sizeof(FileStream));

    Stream_Init(&self->super, &gFileStreamClass, kStreamKind_Text);
    self->vm = vm;
    self->name = strdup(name);
    self->path = strdup(path);
    self->fd = fd;
    self->fsid = attr.fsid;
    self->ino = attr.ino;
    self->next = vm->fileStreams;
    vm->fileStreams = self;

    *pOutStream = &self->super;
    return 0;
}

bool FileStream_IsReading(const struct VM* _Nonnull vm, const char* _Nonnull path)
{
    fs_attr_t attr;

    if (vm->fileStreams == NULL || fs_attr(NULL, path, &attr) != 0) {
        return false;
    }

    for (const FileStream* fsp = vm->fileStreams; fsp; fsp = fsp->next) {
        if (fsp->fsid == attr.fsid && fsp->ino == attr.ino) {
            return true;
        }
    }
    return false;
}
