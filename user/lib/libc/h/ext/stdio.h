// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _EXT_STDIO_H
#define _EXT_STDIO_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <stdio.h>
#include <stdarg.h>
#include <_ssize.h>

__CPP_BEGIN

// Serena specific stdio extensions

// All functions that open a stream support the additional mode character 'u', e.g.
// fopen(path, "ru"). It creates an unlocked stream: the stdio functions don't lock
// the stream which makes operations like getc() and putc() a lot faster. However it
// is up to the caller to ensure that only one vcpu at a time uses the stream. Note
// that fflush(NULL) and exit() flush all open streams, including unlocked ones.
// freopen() and fdreopen() ignore 'u': the stream stays locked or unlocked.

// A stream defined by a set of callbacks
typedef ssize_t (*FILE_Read)(void * _Nonnull self, void * _Nonnull buffer, ssize_t nBytesToRead);
typedef ssize_t (*FILE_Write)(void * _Nonnull self, const void * _Nonnull buffer, ssize_t nBytesToWrite);
typedef long long (*FILE_Seek)(void * _Nonnull self, long long offset, int whence);
typedef int (*FILE_Close)(void * _Nonnull self);

typedef struct FILE_Callbacks {
    FILE_Read _Nullable     read;
    FILE_Write _Nullable    write;
    FILE_Seek _Nullable     seek;
    FILE_Close _Nullable    close;
} FILE_Callbacks;

// A memory-backed stream
typedef struct FILE_Memory {
    // The (initial) memory block. If it is NULL then the stream allocates a block
    // of initialCapacity bytes (none if initialCapacity is 0). The block is
    // reallocated if necessary and the current capacity is < maximumCapacity.
    // It must be a malloc()'d block in this case. Note that 'base' is stale
    // after a reallocation: use filemem() before fclose() to get the current
    // block if the stream doesn't free it (no _IOM_FREE_ON_CLOSE).
    void* _Nullable     base;
    size_t              initialEof;         // initial file size. A fwrite() issued to a stream right after opening in append mode will write data starting at this location
    size_t              initialCapacity;    // Capacity of the initial memory block. This is the size to which a file will grow before an attempt is made to allocate a bigger block
    size_t              maximumCapacity;    // max size to which the memory block is allowed to grow. If initialCapacity == maximumCapacity then the stream will not grow the memory block
    unsigned int        options;            // See _IOM_xxx definitions
} FILE_Memory;

// Free the file memory block when fclose() is called
#define _IOM_FREE_ON_CLOSE  1

typedef struct FILE_MemoryQuery {
    void* _Nullable     base;           // current memory block base pointer
    size_t              eof;            // offset to where the EOF is in the memory block (aka how much data was written)
    size_t              capacity;       // how big the memory block really is. Difference between capacity and EOF is storage not used by the file
} FILE_MemoryQuery;


// Reopens the stream 's' on the file descriptor 'fd'
extern FILE * _Nullable fdreopen(int fd, const char * _Nonnull _Restrict mode, FILE * _Nonnull _Restrict s);

// Creates a stream which uses the provided callbacks to implement the read,
// write, seek and close operations. This function does not associate a buffer
// with the stream.
extern FILE * _Nullable fopen_callbacks(void* _Nullable _Restrict context, const FILE_Callbacks * _Nonnull _Restrict callbacks, const char* _Nonnull _Restrict mode);

// Creates a stream which is backed by a memory region/block. This function does
// not associate a buffer with the stream.
extern FILE * _Nullable fopen_memory(FILE_Memory * _Nonnull _Restrict mem, const char * _Nonnull _Restrict mode);

extern int filemem(FILE * _Nonnull _Restrict s, FILE_MemoryQuery * _Nonnull _Restrict query);

// Like tmpnam() but always stores the name in 'filename'
extern char * _Nullable tmpnam_r(char * _Nonnull filename);


// Integer only versions of printf()
extern int iprintf(const char * _Nonnull _Restrict format, ...);
extern int viprintf(const char * _Nonnull _Restrict format, va_list ap);

extern int fiprintf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...);
extern int vfiprintf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, va_list ap);

extern int siprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...);
extern int vsiprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, va_list ap);

extern int sniprintf(char * _Nullable _Restrict buffer, size_t bufsiz, const char * _Nonnull _Restrict format, ...);
extern int vsniprintf(char * _Nullable _Restrict buffer, size_t bufsiz, const char * _Nonnull _Restrict format, va_list ap);

extern int asiprintf(char * _Nullable * _Nonnull str_ptr, const char * _Nonnull _Restrict format, ...);
extern int vasiprintf(char * _Nullable * _Nonnull str_ptr, const char * _Nonnull _Restrict format, va_list ap);


// Integer only versions of scanf()
extern int iscanf(const char * _Nonnull _Restrict format, ...);
extern int viscanf(const char * _Nonnull _Restrict format, va_list ap);

extern int fiscanf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...);
extern int vfiscanf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, va_list ap);

extern int siscanf(const char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...);
extern int vsiscanf(const char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, va_list ap);

__CPP_END

#endif /* _EXT_STDIO_H */
