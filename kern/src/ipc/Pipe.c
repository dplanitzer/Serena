// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "Pipe.h"
#include <assert.h>
#include <ext/math.h>
#include <kern/cbuf.h>
#include <kern/kernlib.h>
#include <kpi/fd.h>
#include <sched/cnd.h>
#include <sched/mtx.h>


final_class_ivars(Pipe, Object,
    mtx_t       mtx;
    cnd_t       reader;
    cnd_t       writer;
    size_t      readerCount;
    size_t      writerCount;
    cbuf_t      buffer;
    EventSource readerSource;   // Observed by those who monitor the read end
    EventSource writerSource;   // Observed by those who monitor the write end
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
    EventSource_Init(&self->readerSource);
    EventSource_Init(&self->writerSource);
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

void Pipe_deinit(PipeRef _Nonnull self)
{
    EventSource_Deinit(&self->writerSource);
    EventSource_Deinit(&self->readerSource);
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

// Returns the number of bytes that can be written without blocking.
size_t Pipe_GetNonBlockingWritableCount(PipeRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t nbytes = cbuf_writable(&self->buffer);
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

    // No wakeup needed: readers only wait for data and writers only wait
    // for space. Opening a pipe end provides neither.
    mtx_unlock(&self->mtx);
}

void Pipe_Close(PipeRef _Nonnull self, int end)
{
    mtx_lock(&self->mtx);
    switch (end) {
        case kPipeEnd_Read:
            // Every Pipe_Close() must balance a Pipe_Open()
            assert(self->readerCount > 0);
            self->readerCount--;
            if (self->readerCount == 0) {
                EventSource_Post(&self->writerSource, 0);
            }
            break;

        case kPipeEnd_Write:
            assert(self->writerCount > 0);
            self->writerCount--;
            if (self->writerCount == 0) {
                EventSource_Post(&self->readerSource, 0);
            }
            break;

        default:
            abort();
    }

    cnd_broadcast(&self->reader);
    cnd_broadcast(&self->writer);
    mtx_unlock(&self->mtx);
}

errno_t Pipe_GetEventSource(PipeRef _Nonnull self, int end, evm_change_t* _Nonnull chg, EventSource* _Nullable * _Nonnull pOutSource)
{
    // The capacity never changes
    if (chg->min_read > self->buffer.capacity || chg->min_write > self->buffer.capacity) {
        return EINVAL;
    }

    if (chg->min_read == 0) {
        chg->min_read = 1;
    }
    if (chg->min_write == 0) {
        // A write of up to PIPE_BUF bytes is all or nothing. It could fail with
        // EAGAIN if we would report less space
        chg->min_write = PIPE_BUF;
    }

    *pOutSource = (end == kPipeEnd_Read) ? &self->readerSource : &self->writerSource;
    return EOK;
}

bool Pipe_QueryEvents(PipeRef _Nonnull self, int end, const EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    unsigned int events = 0;

    mtx_lock(&self->mtx);

    if (end == kPipeEnd_Read) {
        const size_t nbytes = cbuf_readable(&self->buffer);
        const bool isHungUp = (self->writerCount == 0);

        if (isHungUp) {
            events |= FD_EVT_HANGUP;
        }
        if ((reg->events & FD_EVT_READABLE) != 0 && (nbytes >= reg->min_read || (isHungUp && nbytes > 0))) {
            events |= FD_EVT_READABLE;
        }
        evt->data[0] = (intptr_t)nbytes;
    }
    else {
        const size_t nbytes = cbuf_writable(&self->buffer);

        if (self->readerCount == 0) {
            events |= FD_EVT_ERROR;
        }
        else {
            if ((reg->events & FD_EVT_WRITABLE) != 0 && nbytes >= reg->min_write) {
                events |= FD_EVT_WRITABLE;
            }
            evt->data[1] = (intptr_t)nbytes;
        }
    }

    mtx_unlock(&self->mtx);

    evt->events = events;
    return events != 0;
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
            EventSource_PostWritable(&self->writerSource, cbuf_writable(&self->buffer), 0);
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
                    EventSource_PostReadable(&self->readerSource, cbuf_readable(&self->buffer), 0);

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
