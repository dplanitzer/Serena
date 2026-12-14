//
//  __fopen_memory_init.c
//  libc
//
//  Created by Dietmar Planitzer on 1/29/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdlib.h>
#include <string.h>
#include <ext/limits.h>


// We implement POSIX zero-fill gap semantic in the sense that we maintain at
// most one zero-fill gap at the very end of the memory file. This gap is zero-
// filled on __mem_read(). The __mem_write() function hard-fills the portion of
// the zero-fill gap with real 0 values if the current file position is inside
// a sub-range of the zero-fill gap. So this looks like this:
//
//                                  zero-fill gap
// -------------------------------------------------------
// |mmmmmmmmmmmmmmmmmmmmmmmmmmmm|                        |
// -------------------------------------------------------
//    allocated store           storeCapacity            eofPosition
//


ssize_t __mem_read(__Memory_FILE_Vars* _Nonnull mp, void* pBuffer, ssize_t nBytesToRead)
{
    if (nBytesToRead <= 0 || mp->currentPosition >= mp->eofPosition) {
        return 0;
    }


    // single-byte reads
    if (nBytesToRead == 1) {
        *((char*)pBuffer) = (mp->currentPosition < mp->currentCapacity) ? mp->store[mp->currentPosition] : 0;
        mp->currentPosition++;
        return 1;
    }


    // multi-byte reads. The bytes in front of currentCapacity come from the
    // store. The bytes at and after currentCapacity are in the zero-fill gap.
    const size_t nBytesRead = __min((size_t)nBytesToRead, mp->eofPosition - mp->currentPosition);
    const size_t nBytesToCopy = (mp->currentPosition < mp->currentCapacity) ? __min(nBytesRead, mp->currentCapacity - mp->currentPosition) : 0;
    const size_t nBytesToZero = nBytesRead - nBytesToCopy;

    if (nBytesToCopy > 0) {
        memcpy(pBuffer, &mp->store[mp->currentPosition], nBytesToCopy);
    }
    if (nBytesToZero > 0) {
        memset((char*)pBuffer + nBytesToCopy, 0, nBytesToZero);
    }
    mp->currentPosition += nBytesRead;

    return (ssize_t)nBytesRead;
}

static ssize_t __mem_write(__Memory_FILE_Vars* _Nonnull mp, const void* pBytes, ssize_t nBytesToWrite)
{
    if (nBytesToWrite <= 0) {
        return 0;
    }

    // C99 7.19.5.3: all writes in append mode go to the end of the file
    if (mp->flags.append) {
        mp->currentPosition = mp->eofPosition;
    }

    const size_t newCurrentPosition = (mp->currentPosition > SIZE_MAX - (size_t)nBytesToWrite) ? SIZE_MAX : mp->currentPosition + nBytesToWrite;

    if (newCurrentPosition > mp->currentCapacity && mp->currentCapacity < mp->maximumCapacity) {
        // This write requires that we expand the backing store
        const size_t autoGrowCapacity = (mp->currentCapacity > 0) ? mp->currentCapacity * 2 : 512;
        const size_t newCapacity = __min(__max(autoGrowCapacity, newCurrentPosition), mp->maximumCapacity);     // the new final position could end up past what auto-grow would give us
        char* pNewStore = realloc(mp->store, newCapacity);

        // Note that we simply fall through to the copying code below if the allocation
        // failed. This is fine because we don't update the backing store pointer and
        // capacity in this case. We do it this way because we may actually be able to
        // write the first X bytes without expanding the store and it's only the second
        // set of Y bytes that require that we expand the store. We want to write to the
        // file what we can write before giving up. 
        if (pNewStore) {
            // Zero-fill the portion of the zero-fill gap that we might have just realized
            // by expanding the backing store.
            const size_t nBytesToClear = (mp->eofPosition > mp->currentCapacity) ? newCapacity - mp->currentCapacity : 0;
            if (nBytesToClear) {
                memset(&pNewStore[mp->currentCapacity], 0, nBytesToClear);
            }

            mp->store = pNewStore;
            mp->currentCapacity = newCapacity;
        }
    }

    // Clamp the number of bytes to write to the available backing store capacity.
    // The "disk" is full if we can't write a single byte. This includes a current
    // position at or beyond the end of the store.
    if (mp->currentPosition >= mp->currentCapacity) {
        errno = ENOSPC;
        return -1;
    }

    const size_t nBytesWritten = __min((size_t)nBytesToWrite, mp->currentCapacity - mp->currentPosition);

    memcpy(&mp->store[mp->currentPosition], pBytes, nBytesWritten);
    mp->currentPosition += nBytesWritten;

    if (mp->currentPosition > mp->eofPosition) {
        mp->eofPosition = mp->currentPosition;
    }

    return (ssize_t)nBytesWritten;
}

static long long __mem_seek(__Memory_FILE_Vars* _Nonnull mp, long long offset, int whence)
{
    long long newOffset;

    switch (whence) {
        case SEEK_CUR:
            newOffset = (long long)mp->currentPosition + offset;
            break;

        case SEEK_END:
            newOffset = (long long)mp->eofPosition + offset;
            break;

        case SEEK_SET:
            newOffset = offset;
            break;

        default:
            errno = EINVAL;
            return EOF;
    }

    if (newOffset < 0) {
        errno = EINVAL;
        return EOF;
    }
    if (newOffset > SIZE_MAX) {
        errno = EOVERFLOW;
        return EOF;
    }

    // Expand EOF out if we were told to seek past the current EOF. The part of
    // the store between the old EOF and the new position may contain stale data.
    // Clear it so that it reads as zeros. The part beyond the store is the
    // zero-fill gap. Note that the next __mem_read() and __mem_write() will take
    // care of the range check and actual backing store expansion.
    const size_t newPos = (size_t)newOffset;
    if (newPos > mp->eofPosition) {
        if (mp->eofPosition < mp->currentCapacity) {
            memset(&mp->store[mp->eofPosition], 0, __min(newPos, mp->currentCapacity) - mp->eofPosition);
        }
        mp->eofPosition = newPos;
    }
    mp->currentPosition = newPos;

    return newPos;
}

static int __mem_close(__Memory_FILE_Vars* _Nonnull mp)
{
    if (mp->flags.freeOnClose) {
        free(mp->store);
    }
    mp->store = NULL;

    return 0;
}

static const FILE_Callbacks __FILE_mem_callbacks = {
    (FILE_Read)__mem_read,
    (FILE_Write)__mem_write,
    (FILE_Seek)__mem_seek,
    (FILE_Close)__mem_close
};



int __fopen_memory_init(__Memory_FILE* _Nonnull _Restrict self, FILE_Memory * _Nonnull _Restrict mem, __FILE_Mode sm)
{
    __Memory_FILE_Vars* mp = &self->v;

    // The initial capacity and EOF must not exceed the maximum capacity
    if (mem->initialCapacity > mem->maximumCapacity || mem->initialEof > mem->maximumCapacity) {
        errno = EINVAL;
        return EOF;
    }

    // Allocate the initial store if the caller didn't provide one. The part up
    // to the initial EOF reads as zeros like the zero-fill gap.
    char* store = mem->base;
    bool didAllocStore = false;
    if (store == NULL && mem->initialCapacity > 0) {
        store = malloc(mem->initialCapacity);
        if (store == NULL) {
            errno = ENOMEM;
            return EOF;
        }
        memset(store, 0, __min(mem->initialEof, mem->initialCapacity));
        didAllocStore = true;
    }

    mp->store = store;
    mp->currentCapacity = mem->initialCapacity;
    mp->maximumCapacity = mem->maximumCapacity;

    if ((sm & __kStreamMode_Append) == __kStreamMode_Append) {
        mp->currentPosition = mem->initialEof;
        mp->eofPosition = mem->initialEof;
    }
    else if ((sm & __kStreamMode_Truncate) == __kStreamMode_Truncate) {
        mp->currentPosition = 0;
        mp->eofPosition = 0;
    }
    else {
        mp->currentPosition = 0;
        mp->eofPosition = mem->initialEof;
    }

    mp->flags.freeOnClose = ((mem->options & _IOM_FREE_ON_CLOSE) != 0) ? 1 : 0;
    mp->flags.append = ((sm & __kStreamMode_Append) != 0) ? 1 : 0;

    if (__fopen_init((FILE*)self, mp, &__FILE_mem_callbacks, sm) != 0) {
        if (didAllocStore) {
            free(store);
        }
        return EOF;
    }

    return 0;
}
