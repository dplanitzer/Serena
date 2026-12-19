//
//  Pipe.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/9/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include "Pipe.h"
#include <ext/math.h>
#include <ext/nanotime.h>
#include <kern/cbuf.h>
#include <kern/kernlib.h>
#include <kpi/file.h>
#include <sched/cnd.h>
#include <sched/mtx.h>


final_class_ivars(Pipe, Object,
    mtx_t   mtx;
    cnd_t   reader;
    cnd_t   writer;
    size_t  readerCount;
    size_t  writerCount;
    cbuf_t  buffer;
);



// Creates a pipe with the given buffer size. The buffer is at least PIPE_BUF
// bytes big because an atomic write of up to PIPE_BUF bytes must fit into the
// pipe as a whole.
errno_t Pipe_Create(size_t bufferSize, PipeRef _Nullable * _Nonnull pOutPipe)
{
    decl_try_err();
    PipeRef self;

    try(Object_Create(class(Pipe), 0, (void**)&self));

    mtx_init(&self->mtx);
    cnd_init(&self->reader);
    cnd_init(&self->writer);
    self->readerCount = 0;
    self->writerCount = 0;
    try(cbuf_init(&self->buffer, __max(bufferSize, PIPE_BUF)));

    *pOutPipe = self;
    return EOK;
    
catch:
    Object_Release(self);
    *pOutPipe = NULL;
    return err;
}

void Pipe_deinit(PipeRef _Nullable self)
{
    cbuf_deinit(&self->buffer);
    cnd_deinit(&self->reader);
    cnd_deinit(&self->writer);
    mtx_deinit(&self->mtx);
}

// Returns the number of bytes that can be read from the pipe without blocking.
size_t Pipe_GetNonBlockingReadableCount(PipeRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t nbytes = cbuf_readable(&self->buffer);
    mtx_unlock(&self->mtx);
    return nbytes;
}

// Returns the number of bytes can be written without blocking.
size_t Pipe_GetNonBlockingWritableCount(PipeRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t nbytes = cbuf_writable(&self->buffer);
    mtx_unlock(&self->mtx);
    return nbytes;
}

// Returns the maximum number of bytes that the pipe is capable at storing.
size_t Pipe_GetCapacity(PipeRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t nbytes = self->buffer.capacity;
    mtx_unlock(&self->mtx);
    return nbytes;
}

void Pipe_Open(PipeRef _Nonnull self, int end)
{
    mtx_lock(&self->mtx);
    switch (end) {
        case kPipeEnd_Read:
            self->readerCount++;
            break;

        case kPipeEnd_Write:
            self->writerCount++;
            break;

        default:
            abort();
    }

    cnd_broadcast(&self->reader);
    cnd_broadcast(&self->writer);
    mtx_unlock(&self->mtx);
}

void Pipe_Close(PipeRef _Nonnull self, int end)
{
    mtx_lock(&self->mtx);
    switch (end) {
        case kPipeEnd_Read:
            if (self->readerCount > 0) {
                self->readerCount--;
            }
            break;

        case kPipeEnd_Write:
            if (self->writerCount > 0) {
                self->writerCount--;
            }
            break;

        default:
            abort();
    }

    cnd_broadcast(&self->reader);
    cnd_broadcast(&self->writer);
    mtx_unlock(&self->mtx);
}

// Reads up to 'nBytesToRead' bytes from the pipe. Blocks the caller while the
// pipe is empty and at least one write end is open. Returns as soon as some
// data is available, which may be less than 'nBytesToRead'. Returns 0 bytes
// (EOF) if the pipe is empty and all write ends are closed. Returns EAGAIN
// instead of blocking if 'allowBlocking' is false.
errno_t Pipe_Read(PipeRef _Nonnull self, void* _Nonnull pBuffer, ssize_t nBytesToRead, bool allowBlocking, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    ssize_t nBytesRead = 0;

    if (nBytesToRead > 0) {
        mtx_lock(&self->mtx);

        for (;;) {
            // Return as soon as some data is available. cbuf_gets() copies
            // everything that is available up to 'nBytesToRead' in one go.
            nBytesRead = (ssize_t)cbuf_gets(&self->buffer, pBuffer, nBytesToRead);
            if (nBytesRead > 0) {
                break;
            }

            // EOF: the pipe is empty and all write ends are closed
            if (self->writerCount == 0) {
                break;
            }

            if (allowBlocking) {
                // Wait for a writer to make data available
                if ((err = cnd_wait_abortable(&self->reader, &self->mtx)) != EOK) {
                    break;
                }
            } else {
                err = EAGAIN;
                break;
            }
        }

        // Wake writers which are waiting for space in the pipe
        if (nBytesRead > 0) {
            cnd_broadcast(&self->writer);
        }

        mtx_unlock(&self->mtx);
    }

    *nOutBytesRead = nBytesRead;
    return err;
}

errno_t Pipe_Write(PipeRef _Nonnull self, const void* _Nonnull pBytes, ssize_t nBytesToWrite, bool allowBlocking, ssize_t* _Nonnull nOutBytesWritten)
{
    decl_try_err();
    ssize_t nBytesWritten = 0;
    // A write of at most PIPE_BUF bytes is atomic: its data is not interleaved
    // with data from other writers. Such a write is done in one go once the
    // pipe has enough space for all of it. The pipe buffer is at least PIPE_BUF
    // bytes big (see Pipe_Create()).
    const bool isAtomic = (nBytesToWrite <= PIPE_BUF) ? true : false;

    if (nBytesToWrite > 0) {
        mtx_lock(&self->mtx);

        for (;;) {
            // Nobody can ever read the data if all read ends are closed. Check
            // this before every write and after every wait, not just when the
            // pipe is full.
            if (self->readerCount == 0) {
                err = (nBytesWritten == 0) ? EPIPE : EOK;
                break;
            }

            if (!isAtomic || cbuf_writable(&self->buffer) >= (size_t)nBytesToWrite) {
                const size_t nChunkSize = cbuf_puts(&self->buffer, &((const char*)pBytes)[nBytesWritten], nBytesToWrite - nBytesWritten);

                if (nChunkSize > 0) {
                    nBytesWritten += nChunkSize;

                    // Wake readers which are waiting for data. Do this right away
                    // and not just at the end so that they can consume the data
                    // while we may have to wait for more space in the pipe.
                    cnd_broadcast(&self->reader);

                    if (nBytesWritten == nBytesToWrite) {
                        break;
                    }
                }
            }

            // The pipe doesn't have enough space. cbuf_puts() copies as much
            // as fits, so a partial chunk means that there is no space left.
            // An atomic write gets here without writing anything if the pipe
            // can not take all of its data right now.
            if (allowBlocking) {
                // Wait for a reader to make space available
                if ((err = cnd_wait_abortable(&self->writer, &self->mtx)) != EOK) {
                    err = (nBytesWritten == 0) ? err : EOK;
                    break;
                }
            } else {
                err = (nBytesWritten == 0) ? EAGAIN : EOK;
                break;
            }
        }

        mtx_unlock(&self->mtx);
    }

    *nOutBytesWritten = nBytesWritten;    
    return err;
}


class_func_defs(Pipe, Object,
override_func_def(deinit, Pipe, Object)
);
