// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef Pipe_h
#define Pipe_h

#include <stdbool.h>
#include <kern/errno.h>
#include <kobj/Object.h>
#include <kpi/pipe.h>
#include <kpi/types.h>


enum {
    kPipeEnd_Read,
    kPipeEnd_Write
};


// The size of the buffer of a pipe that user space creates. Bigger than PIPE_BUF
// so that a writer can be woken up while the reader still has data to read.
#define PIPE_CAPACITY   1024


final_class(Pipe, Object);


// Creates the pipe with both ends closed
extern errno_t Pipe_Create(size_t bufferSize, PipeRef _Nullable * _Nonnull pOutPipe);

extern void Pipe_Open(PipeRef _Nonnull self, int end);
extern void Pipe_Close(PipeRef _Nonnull self, int end);

// Returns the number of bytes that can be read from the pipe without blocking.
extern size_t Pipe_GetNonBlockingReadableCount(PipeRef _Nonnull self);

// Returns the number of bytes that can be written without blocking.
extern size_t Pipe_GetNonBlockingWritableCount(PipeRef _Nonnull self);

// Reads up to 'nBytesToRead' bytes from the pipe. Blocks the caller while the
// pipe is empty and at least one write end is open. Returns as soon as some
// data is available, which may be less than 'nBytesToRead'. Returns 0 bytes
// (EOF) if the pipe is empty and all write ends are closed. Returns EAGAIN
// instead of blocking if 'allowBlocking' is false and the pipe is empty while
// at least one write end is open.
extern errno_t Pipe_Read(PipeRef _Nonnull self, void* _Nonnull pBuffer, ssize_t nBytesToRead, bool allowBlocking, ssize_t* _Nonnull nOutBytesRead);

// Writes 'nBytesToWrite' bytes to the pipe. Blocks the caller until all bytes
// have been written. Returns EPIPE if all read ends are closed before any byte
// could be written. Returns the partial count if all read ends are closed after
// some bytes have been written. A write of at most PIPE_BUF bytes is atomic:
// it is not interleaved with data from other writers. If 'allowBlocking' is
// false then only as many bytes are written as fit into the pipe; EAGAIN is
// returned if no byte could be written. An atomic write is either done
// completely or not at all (EAGAIN) in this case.
extern errno_t Pipe_Write(PipeRef _Nonnull self, const void* _Nonnull pBytes, ssize_t nBytesToWrite, bool allowBlocking, ssize_t* _Nonnull nOutBytesWritten);

#endif /* Pipe_h */
