// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/atomic.h>
#include <ext/nanotime.h>
#include <ext/stdio.h>
#include <serena/_syscall.h>
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/mtx.h>
#include "asserts.h"

// Every operation is repeated until this much time has passed. The clock isn't very
// precise. So this should not be much shorter
#define MIN_TIME_MS     1000

// Every measurement is done this many times. Something else that runs in the background
// makes a run slower but never faster. So the fastest run is the most accurate one
#define NUM_RUNS        3

#define STREAM_BUFFER_SIZE  512

#define COPY_SIZE           4096

// Number of blocks that are allocated while malloc() is measured a second time
#define NUM_LIVE_BLOCKS     200

static mtx_t        gLock;
static atomic_int   gAtomic;
static FILE*        gStream;
static char         gLine[81];
static char*        gSrc;
static char*        gDst;
static size_t       gLength;
static int          gNullFd;
static int          gError;


// The other end of the stream. It costs next to no time
static ssize_t null_read(void* self, void* buf, ssize_t nbytes)
{
    return nbytes;
}

static ssize_t null_write(void* self, const void* buf, ssize_t nbytes)
{
    return nbytes;
}

static const FILE_Callbacks gNullCallbacks = {
    null_read,
    null_write,
    NULL,
    NULL
};

static FILE* open_null_stream(const char* mode)
{
    FILE* s = fopen_callbacks(NULL, &gNullCallbacks, mode);

    assert_not_null(s);
    assert_int_eq(0, setvbuf(s, NULL, _IOFBF, STREAM_BUFFER_SIZE));
    return s;
}


////////////////////////////////////////////////////////////////////////////////

static void do_nothing(void)
{
}

static void do_atomic(void)
{
    (void)atomic_int_fetch_add(&gAtomic, 1);
}

static void do_mtx(void)
{
    mtx_lock(&gLock);
    mtx_unlock(&gLock);
}

// System call without arguments
static void do_syscall_0(void)
{
    (void)_syscall0(SC_nullsys);
}

// The kernel ignores the arguments. So this shows what it costs to pass them
static void do_syscall_3(void)
{
    (void)_syscall3(SC_nullsys, 1, 2, 3);
}

// The generic stub always passes 7 arguments
static void do_syscall_7(void)
{
    (void)_syscall(SC_nullsys, 1, 2, 3, 4, 5, 6, 7);
}

static void do_syscall_error(void)
{
    (void)_syscall1(SC_fd_close, -1);
}

static void do_errno(void)
{
    gError = errno;
}

static void do_fd_write(void)
{
    (void)fd_write(gNullFd, gLine, 1);
}

static void do_putc(void)
{
    putc('x', gStream);
}

static void do_getc(void)
{
    (void)getc(gStream);
}

static void do_fputs(void)
{
    fputs(gLine, gStream);
}

static void do_fprintf(void)
{
    fprintf(gStream, "Line %d\n", 1234);
}

static void do_memcpy_small(void)
{
    memcpy(gDst, gSrc, 5);
}

static void do_memcpy_large(void)
{
    memcpy(gDst, gSrc, COPY_SIZE);
}

static void do_memcpy_misaligned(void)
{
    memcpy(gDst, gSrc + 1, COPY_SIZE);
}

// Moving to a higher address in the same block requires a back to front copy
static void do_memmove_79(void)
{
    memmove(gDst + 1, gDst, 79);
}

static void do_memmove_large(void)
{
    memmove(gDst + 1, gDst, COPY_SIZE);
}

static void do_memset_12(void)
{
    memset(gDst, 0, 12);
}

static void do_memset_80(void)
{
    memset(gDst, 0, 80);
}

static void do_memset_large(void)
{
    memset(gDst, 0, COPY_SIZE);
}

static void do_strlen_5(void)
{
    gLength = strlen(&gLine[80 - 5]);
}

static void do_strlen_12(void)
{
    gLength = strlen(&gLine[80 - 12]);
}

static void do_strlen_80(void)
{
    gLength = strlen(&gLine[80 - 80]);
}

static void do_malloc(void)
{
    free(malloc(32));
}


// Returns how long a single call of 'func' takes on average in 1/100 microseconds.
static long measure_run(void (*func)(void))
{
    nanotime_t start, now, elapsed;
    long count = 0;
    long batch = 100;
    long ms;

    clock_time(CLOCK_MONOTONIC, &start);
    do {
        for (long i = 0; i < batch; i++) {
            func();
        }
        count += batch;
        batch = count;

        clock_time(CLOCK_MONOTONIC, &now);
        nanotime_sub(&elapsed, &now, &start);
        ms = (long)nanotime_ms(&elapsed);
    } while (ms < MIN_TIME_MS);

    return (long)(((long long)ms * 100000ll) / (long long)count);
}

// Prints the average time of a single call of 'func' for the fastest and the slowest run.
static void measure(const char* name, void (*func)(void))
{
    long fastest = 0;
    long slowest = 0;

    for (int i = 0; i < NUM_RUNS; i++) {
        const long t = measure_run(func);

        if (i == 0 || t < fastest) {
            fastest = t;
        }
        if (i == 0 || t > slowest) {
            slowest = t;
        }
    }

    printf("%-24s %6ld.%02ld us  (slowest %ld.%02ld us)\n", name,
        fastest / 100, fastest % 100, slowest / 100, slowest % 100);
    fflush(stdout);
}

// Measures what system calls, locks and stdio functions cost if nobody else uses the
// lock. All times include the time for a function call and the loop, which is what the
// first line shows.
void speed_test(int argc, char *argv[])
{
    assert_int_eq(0, mtx_init(&gLock, mtx_plain));
    for (int i = 0; i < 80; i++) {
        gLine[i] = 'x';
    }

    measure("Empty function", do_nothing);
    measure("Atomic add", do_atomic);
    measure("Lock and unlock", do_mtx);

    gNullFd = fs_open(NULL, "/dev/null", O_RDWR);
    assert_int_ge(0, gNullFd);
    measure("System call, 0 args", do_syscall_0);
    measure("System call, 3 args", do_syscall_3);
    measure("System call, 7 args", do_syscall_7);
    measure("System call, error", do_syscall_error);
    measure("Reading errno", do_errno);
    measure("fd_write(), /dev/null", do_fd_write);
    fd_close(gNullFd);

    gStream = open_null_stream("w");
    measure("putc()", do_putc);
    measure("fputs(), 80 characters", do_fputs);
    measure("fprintf(\"Line %d\\n\")", do_fprintf);
    fclose(gStream);

    gStream = open_null_stream("r");
    measure("getc()", do_getc);
    fclose(gStream);

    measure("strlen(), 5 characters", do_strlen_5);
    measure("strlen(), 12 characters", do_strlen_12);
    measure("strlen(), 80 characters", do_strlen_80);

    gSrc = calloc(COPY_SIZE + 4, 1);
    gDst = calloc(COPY_SIZE + 4, 1);
    assert_not_null(gSrc);
    assert_not_null(gDst);
    measure("memcpy(), 5 bytes", do_memcpy_small);
    measure("memcpy(), 4 KB", do_memcpy_large);
    measure("memcpy(), 4 KB, odd src", do_memcpy_misaligned);
    measure("memmove(), 79 bytes up", do_memmove_79);
    measure("memmove(), 4 KB up", do_memmove_large);
    measure("memset(), 12 bytes", do_memset_12);
    measure("memset(), 80 bytes", do_memset_80);
    measure("memset(), 4 KB", do_memset_large);
    free(gSrc);
    free(gDst);

    gStream = open_null_stream("wu");
    measure("putc(), unlocked", do_putc);
    fclose(gStream);

    gStream = open_null_stream("ru");
    measure("getc(), unlocked", do_getc);
    fclose(gStream);

    measure("malloc() and free()", do_malloc);

    static void* blocks[NUM_LIVE_BLOCKS];
    for (int i = 0; i < NUM_LIVE_BLOCKS; i++) {
        blocks[i] = malloc(32);
        assert_not_null(blocks[i]);
    }
    measure("same, 200 live blocks", do_malloc);
    for (int i = 0; i < NUM_LIVE_BLOCKS; i++) {
        free(blocks[i]);
    }

    mtx_destroy(&gLock);
}
