// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <dispatch.h>
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/pipe.h>
#include <serena/process.h>
#include "asserts.h"

static int fds[2];
static dispatch_t gDispatcher;


void pipe_test(int argc, char *argv[])
{
    int fds[2];

    assert_ok(pipe_create(fds));
    printf("rioc: %d, wioc: %d\n", fds[PIPE_FD_READ], fds[PIPE_FD_WRITE]);

    const char* pBytesToWrite = "Hello World";
    size_t nBytesToWrite = strlen(pBytesToWrite) + 1;
    ssize_t nBytesWritten = fd_write(fds[PIPE_FD_WRITE], pBytesToWrite, nBytesToWrite);
    assert_ssize_ge(0, nBytesWritten);
    printf("written: %s, nbytes: %zd\n", pBytesToWrite, nBytesWritten);
    assert_ssize_eq(nBytesToWrite, nBytesWritten);

    assert_ok(fd_close(fds[PIPE_FD_WRITE]));

    char pBuffer[64];
    ssize_t nBytesRead = fd_read(fds[PIPE_FD_READ], pBuffer, nBytesWritten);
    assert_ssize_ge(0, nBytesRead);
    printf("read: %s, nbytes: %zd\n", pBuffer, nBytesRead);
    assert_ssize_eq(nBytesToWrite, nBytesRead);
    assert_int_eq(0, strcmp(pBuffer, pBytesToWrite));

    // Should get EOF now since we already closed the write side
    nBytesRead = fd_read(fds[PIPE_FD_READ], pBuffer, 1);
    assert_ssize_eq(0, nBytesRead);
    printf("write side is closed, read: nbytes: %zd\n", nBytesRead);

    assert_ok(fd_close(fds[PIPE_FD_READ]));
    printf("ok\n");
}

////////////////////////////////////////////////////////////////////////////////

static void OnReadFromPipe(int fd)
{
    char buf[16];
    size_t nBytesToRead = sizeof(buf) - 1;  // leave room for the terminating NUL
    nanotime_t dly;
    
    nanotime_from_ms(&dly, 200);

    while (true) {
        //clock_sleep(CLOCK_MONOTONIC, 0, &dly);
        buf[0] = '\0';
        const ssize_t nBytesRead = fd_read(fd, buf, nBytesToRead);
        assert_ssize_ge(0, nBytesRead);
        buf[nBytesRead] = '\0';

        printf("Reader: '%s' -> %d\n", buf, nBytesRead);
    }
}

static void OnWriteToPipe(int fd)
{
    const char* bytes = "Hello";
    size_t nBytesToWrite = strlen(bytes);
    nanotime_t dur;
    
    nanotime_from_ms(&dur, 20);
    
    while (true) {
        clock_sleep(CLOCK_MONOTONIC, 0, &dur);
        const ssize_t nBytesWritten = fd_write(fd, bytes, nBytesToWrite);
        assert_ssize_ge(0, nBytesWritten);

        printf("Writer: '%s'-> %d\n", bytes, nBytesWritten);
    }
}


void pipe2_test(int argc, char *argv[])
{
    assert_ok(pipe_create(fds));

    dispatch_attr_t attr = DISPATCH_ATTR_INIT_FIXED_CONCURRENT_UTILITY(2);
    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnWriteToPipe, (void*)fds[PIPE_FD_WRITE]));
    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnReadFromPipe, (void*)fds[PIPE_FD_READ]));
}

////////////////////////////////////////////////////////////////////////////////

#define CAPACITY    1024
#define BIG_SIZE    (CAPACITY + 500)

static char gOutBuf[BIG_SIZE];
static char gInBuf[BIG_SIZE];

// A pipe has space for two atomic writes of the maximum size
void pipe_capacity_test(int argc, char *argv[])
{
    int fds[2];

    for (int i = 0; i < BIG_SIZE; i++) {
        gOutBuf[i] = (char)(i * 7 + (i >> 8));   // every block of 256 bytes is different
    }

    assert_ok(pipe_create(fds));
    const int rd = fds[PIPE_FD_READ];
    const int wr = fds[PIPE_FD_WRITE];
    assert_int_eq(0, fd_setflags(rd, FD_FOP_ADD, O_NONBLOCK));
    assert_int_eq(0, fd_setflags(wr, FD_FOP_ADD, O_NONBLOCK));


    // Fill the pipe
    assert_ssize_eq(PIPE_BUF, fd_write(wr, gOutBuf, PIPE_BUF));
    assert_ssize_eq(PIPE_BUF, fd_write(wr, &gOutBuf[PIPE_BUF], PIPE_BUF));
    errno = 0;
    assert_ssize_eq(-1, fd_write(wr, gOutBuf, 1));
    assert_int_eq(EAGAIN, errno);


    // An atomic write is done completely or not at all
    assert_ssize_eq(PIPE_BUF - 1, fd_read(rd, gInBuf, PIPE_BUF - 1));
    errno = 0;
    assert_ssize_eq(-1, fd_write(wr, gOutBuf, PIPE_BUF));
    assert_int_eq(EAGAIN, errno);
    assert_ssize_eq(1, fd_read(rd, &gInBuf[PIPE_BUF - 1], 1));
    assert_ssize_eq(PIPE_BUF, fd_write(wr, gOutBuf, PIPE_BUF));


    // The data arrives in order, also across the end of the buffer
    assert_ssize_eq(PIPE_BUF, fd_read(rd, &gInBuf[PIPE_BUF], PIPE_BUF));
    assert_int_eq(0, memcmp(gInBuf, gOutBuf, 2 * PIPE_BUF));
    assert_ssize_eq(PIPE_BUF, fd_read(rd, gInBuf, BIG_SIZE));
    assert_int_eq(0, memcmp(gInBuf, gOutBuf, PIPE_BUF));


    // A bigger write is cut off at the capacity of the pipe
    assert_ssize_eq(CAPACITY, fd_write(wr, gOutBuf, BIG_SIZE));
    assert_ssize_eq(CAPACITY, fd_read(rd, gInBuf, BIG_SIZE));
    assert_int_eq(0, memcmp(gInBuf, gOutBuf, CAPACITY));
    errno = 0;
    assert_ssize_eq(-1, fd_read(rd, gInBuf, 1));
    assert_int_eq(EAGAIN, errno);

    assert_ok(fd_close(rd));
    assert_ok(fd_close(wr));
}
