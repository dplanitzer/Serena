// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <kern/log.h>
#include <console/Console.h>
#include <ext/__fmt.h>
#include <ext/math.h>
#include <kern/cbuf.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <sched/mtx.h>
#include <string.h>


enum {
    kSink_RingBuffer,
    kSink_Console
};

#define LOG_BUFFER_SIZE 256

static mtx_t        gLock;
static fmt_t        gFormatter;
static fmt_t        gPanicFormatter;    // Separate formatter for the fatal error path, so that we don't depend on the state of gFormatter
static cbuf_t       gRingBuffer;
static char         gLogBuffer[LOG_BUFFER_SIZE];
static int          gCurrentSink;
static bool         gIsPanicking;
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
    ssize_t nBytesWritten;

    if (nbytes <= 0) {
        return 0;
    }

    switch (gCurrentSink) {
        case kSink_Console:
            if (gIsPanicking) {
                Console_WriteUnlocked(gConsole, buffer, nbytes);
                nBytesWritten = nbytes;
            }
            else {
                Console_Write(gConsole, O_WRONLY, buffer, nbytes, &nBytesWritten);
            }
            break;

        default:
            if (gIsPanicking) {
                // Keep the last byte of the log buffer free so that the panic
                // message stays NUL terminated (see log_panic())
                const size_t room = (LOG_BUFFER_SIZE - 1) - cbuf_readable(&gRingBuffer);

                nBytesWritten = cbuf_puts(&gRingBuffer, buffer, __min((size_t)nbytes, room));
            }
            else {
                nBytesWritten = cbuf_puts(&gRingBuffer, buffer, nbytes);
            }
            break;
    }

    return nBytesWritten;
}

static ssize_t _lputc(char ch, void* _Nullable s)
{
    return _lwrite(s, &ch, 1);
}


void log_init(void)
{
    mtx_init(&gLock);
    gIsLocking = false;
    gCurrentSink = kSink_RingBuffer;
    cbuf_init_extbuf(&gRingBuffer, gLogBuffer, LOG_BUFFER_SIZE);
    __fmt_init_i(&gFormatter, NULL, _lputc, _lwrite, false);
    __fmt_init_i(&gPanicFormatter, NULL, _lputc, _lwrite, false);
}

void log_start_locking(void)
{
    gIsLocking = true;
}

static errno_t log_open_console(void)
{
    return (gConsole) ? EOK : ENODEV;
}

bool log_switch_to_console(void)
{
    decl_try_err();
    bool r = false;

    _log_lock();

    if (gCurrentSink != kSink_Console) {
        err = log_open_console();
        if (err == EOK) {
            gCurrentSink = kSink_Console;
            r = true;
        }
    }
    else {
        r = true;
    }

    _log_unlock();
    return r;
}


bool log_panic(void)
{
    gIsPanicking = true;

    if (gConsole) {
        gCurrentSink = kSink_Console;
        return true;
    }

    // Drop whatever is stored in the ring buffer to make room for the panic
    // message. The message is stored contiguously starting at log_buffer()[0]
    // and it is NUL terminated because _lwrite() never fills the last byte.
    gCurrentSink = kSink_RingBuffer;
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
    if (gCurrentSink == kSink_RingBuffer) {
        nbytes = cbuf_gets(&gRingBuffer, buf, nBytesToRead);
    }
    else {
        nbytes = 0;
    }
    _log_unlock();
    return nbytes;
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
