// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Redirector.h"
#include "FileStream.h"
#include "Script.h"
#include "Utilities.h"
#include <errno.h>
#include <string.h>


void Redirector_Begin(Redirector* _Nonnull self, VM* _Nonnull vm)
{
    memset(self, 0, sizeof(Redirector));
    self->savedOut = vm->out;
    self->savedTerm = vm->term;
    self->savedInFd = vm->inFd;
    self->savedOutFd = vm->outFd;
    self->savedErrFd = vm->errFd;
}

int Redirector_Redirect(Redirector* _Nonnull self, VM* _Nonnull vm, unsigned int streams, bool isAppend, const char* _Nonnull path)
{
    if (streams != kStream_In && FileStream_IsReading(vm, path)) {
        return EFILEINUSE;
    }

    // Background commands may write to the same file. So the stream has to be a locked one
    FILE* fp = open_file(vm->wd, path, (streams == kStream_In) ? "r" : (isAppend) ? "a" : "w");

    if (fp == NULL) {
        return errno;
    }
    self->files[self->fileCount++] = fp;

    if ((streams & kStream_In) != 0) {
        vm->inFd = fileno(fp);
    }
    if ((streams & kStream_Out) != 0) {
        self->term = ft_ctx_create(NULL, fp);
        if (self->term == NULL) {
            return errno;
        }

        vm->out = fp;
        vm->term = self->term;
        vm->outFd = fileno(fp);
    }
    if ((streams & kStream_Err) != 0) {
        vm->errFd = fileno(fp);
    }

    return 0;
}

int Redirector_End(Redirector* _Nonnull self, VM* _Nonnull vm)
{
    int err = 0;

    vm->out = self->savedOut;
    vm->term = self->savedTerm;
    vm->inFd = self->savedInFd;
    vm->outFd = self->savedOutFd;
    vm->errFd = self->savedErrFd;

    ft_ctx_destroy(self->term);
    for (size_t i = 0; i < self->fileCount; i++) {
        const bool hasError = (ferror(self->files[i])) ? true : false;

        if (fclose(self->files[i]) != 0) {
            err = errno;
        }
        else if (hasError && err == 0) {
            err = EIO;
        }
    }

    return err;
}
