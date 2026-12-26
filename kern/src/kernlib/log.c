// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <kern/log.h>
#include <console/Console.h>
#include <ext/__fmt.h>
#include <ext/math.h>
#include <kern/cbuf.h>
#include <sched/mtx.h>
#include <string.h>


#define LOG_BUFFER_SIZE 4096   /* Must be a power of 2 */

static mtx_t        gLock;
static fmt_t        gFormatter;
static fmt_t        gPanicFormatter;    // Separate formatter for the fatal error path, so that we don't depend on the state of gFormatter
static cbuf_t       gRingBuffer;
static char         gLogBuffer[LOG_BUFFER_SIZE];
static bool         gIsPanicking;
static bool         gHasPanicConsole;   // true if the panic message goes to the kernel console instead of the ring buffer
static bool         gIsLocking;         // false until the scheduler is up; the kernel is single-threaded with IRQs off until then


// The log lock is a mutex which records the current vcpu as its owner. There is
// no current vcpu before the scheduler exists, so we don't lock until
// log_start_locking() has been called.
static void _log_lock(void)
{
    if (gIsLocking) {
        mtx_lock(&gLock);
    }
}

static void _log_unlock(void)
{
    if (gIsLocking) {
        mtx_unlock(&gLock);
    }
}


static ssize_t _lwrite(void* _Nullable _Restrict s, const void * _Restrict buffer, ssize_t nbytes)
{
    if (nbytes <= 0) {
        return 0;
    }

    if (gHasPanicConsole) {
        Console_Write(buffer, nbytes);
        return nbytes;
    }

    if (gIsPanicking) {
        // Keep the last byte of the log buffer free so that the panic message
        // stays NUL terminated (see log_panic())
        const size_t room = (LOG_BUFFER_SIZE - 1) - cbuf_readable(&gRingBuffer);

        return cbuf_puts(&gRingBuffer, buffer, __min((size_t)nbytes, room));
    }


    // Make room by dropping the oldest bytes. The newest ones are the most
    // interesting ones
    const size_t count = __min((size_t)nbytes, LOG_BUFFER_SIZE);

    if (count > cbuf_writable(&gRingBuffer)) {
        cbuf_drop(&gRingBuffer, count - cbuf_writable(&gRingBuffer));
    }
    cbuf_puts(&gRingBuffer, (const char*)buffer + (nbytes - count), count);

    return nbytes;
}

static ssize_t _lputc(char ch, void* _Nullable s)
{
    return _lwrite(s, &ch, 1);
}


void log_init(void)
{
    mtx_init(&gLock);
    gIsLocking = false;
    cbuf_init_extbuf(&gRingBuffer, gLogBuffer, LOG_BUFFER_SIZE);
    __fmt_init_i(&gFormatter, NULL, _lputc, _lwrite, false);
    __fmt_init_i(&gPanicFormatter, NULL, _lputc, _lwrite, false);
}

void log_start_locking(void)
{
    gIsLocking = true;
}

bool log_panic(void)
{
    // We may crash again while we are printing the panic message. Continue the
    // message in this case
    if (gIsPanicking) {
        return gHasPanicConsole;
    }
    gIsPanicking = true;

    if (Console_Open()) {
        gHasPanicConsole = true;
        return true;
    }

    // Drop whatever is stored in the ring buffer to make room for the panic
    // message. The message is stored contiguously starting at log_buffer()[0]
    // and it is NUL terminated because _lwrite() never fills the last byte.
    cbuf_clear(&gRingBuffer);
    memset(gLogBuffer, 0, LOG_BUFFER_SIZE);

    return false;
}

void log_panic_vprintf(const char* _Nonnull format, va_list ap)
{
    __fmt_print(&gPanicFormatter, format, ap);
}

void log_panic_printf(const char* _Nonnull format, ...)
{
    va_list ap;

    va_start(ap, format);
    log_panic_vprintf(format, ap);
    va_end(ap);
}


void log_write(const char* _Nonnull buf, ssize_t nbytes)
{
    _log_lock();
    _lwrite(NULL, buf, nbytes);
    _log_unlock();
}

ssize_t log_read(void* _Nonnull buf, ssize_t nBytesToRead)
{
    ssize_t nbytes;

    _log_lock();
    nbytes = cbuf_gets(&gRingBuffer, buf, nBytesToRead);
    _log_unlock();
    return nbytes;
}

void log_copy_tail(char* _Nonnull buf, size_t bufSize)
{
    _log_lock();

    const size_t end = gRingBuffer.writeIdx;
    const size_t nreadable = cbuf_readable(&gRingBuffer);
    const size_t maxCount = bufSize - 1;
    size_t idx = end - __min(nreadable, maxCount);

    if (nreadable > maxCount) {
        // Skip the line that doesn't fit completely, unless it's the only one
        for (size_t i = idx; i != end; i++) {
            if (gRingBuffer.data[__cbuf_mask_index(&gRingBuffer, i)] == '\n') {
                if (i + 1 != end) {
                    idx = i + 1;
                }
                break;
            }
        }
    }

    while (idx != end) {
        *buf++ = gRingBuffer.data[__cbuf_mask_index(&gRingBuffer, idx)];
        idx++;
    }
    *buf = '\0';

    _log_unlock();
}

const char* _Nonnull log_buffer(void)
{
    return gLogBuffer;
}

void printf(const char* _Nonnull format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    vprintf(format, ap);
    va_end(ap);
}

void vprintf(const char* _Nonnull format, va_list ap)
{
    _log_lock();
    __fmt_print(&gFormatter, format, ap);
    _log_unlock();
}
