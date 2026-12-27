// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/pipe.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"

#define CTEST_PATH  "/Users/admin/ctest"
#define SLOT_FLAGS  (O_NONBLOCK | O_PERSISTEXEC)

// The number of the shared descriptor in the child of fd_share_test()
#define CHILD_FD    5


static void delay_ms(int ms)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dly);
}

static void require_args(int expected, int argc)
{
    if (argc != expected) {
        puts("This test is executed by another test");
        exit(1);
    }
}

// Expects that a read from the descriptor of an empty pipe doesn't block
static void expect_would_block(int fd)
{
    char b;

    errno = 0;
    assert_ssize_eq(-1, fd_read(fd, &b, 1));
    assert_int_eq(EAGAIN, errno);
}


////////////////////////////////////////////////////////////////////////////////
// fd_flags_test

static volatile int gReadResult;
static volatile char gReadByte;

static void blocking_reader(void* _Nullable arg)
{
    char b = 0;
    const int r = (int)fd_read((int)arg, &b, 1);

    gReadByte = b;
    gReadResult = r;
}

// O_NONBLOCK and O_PERSISTEXEC belong to the descriptor. All other flags belong to
// the I/O channel
void fd_flags_test(int argc, char *argv[])
{
    int fds[2];
    vcpu_attr_t attr;

    assert_ok(pipe_create(fds));
    const int rd = fds[PIPE_FD_READ];
    const int wr = fds[PIPE_FD_WRITE];


    // Flags are off by default. Changing them returns the old flags
    assert_int_eq(O_RDONLY, fd_flags(rd));
    assert_int_eq(O_WRONLY, fd_flags(wr));
    assert_int_eq(0, fd_setflags(rd, FD_FOP_ADD, O_NONBLOCK));
    assert_int_eq(O_NONBLOCK, fd_setflags(rd, FD_FOP_ADD, O_PERSISTEXEC));
    assert_int_eq(O_RDONLY | SLOT_FLAGS, fd_flags(rd));
    assert_int_eq(O_WRONLY, fd_flags(wr));
    expect_would_block(rd);


    // A duplicate starts out without descriptor flags
    const int rd2 = fd_dup(rd, 0);
    assert_int_ge(0, rd2);
    assert_int_eq(O_RDONLY, fd_flags(rd2));
    assert_int_eq(O_RDONLY | SLOT_FLAGS, fd_flags(rd));


    // The duplicate blocks although the original doesn't
    gReadResult = -2;
    vcpu_attr_init(&attr);
    assert_not_null(vcpu_acquire(blocking_reader, (void*)rd2, &attr));
    delay_ms(200);
    assert_int_eq(-2, gReadResult);
    expect_would_block(rd);
    assert_ssize_eq(1, fd_write(wr, "a", 1));
    delay_ms(200);
    assert_int_eq(1, gReadResult);
    assert_char_eq('a', gReadByte);


    // And the other way around
    assert_int_eq(SLOT_FLAGS, fd_setflags(rd, FD_FOP_REPLACE, 0));
    assert_int_eq(0, fd_setflags(rd2, FD_FOP_REPLACE, O_NONBLOCK));
    assert_int_eq(O_RDONLY, fd_flags(rd));
    assert_int_eq(O_RDONLY | O_NONBLOCK, fd_flags(rd2));
    expect_would_block(rd2);


    // Dup-to clears the flags of the target. Nothing changes if source and target
    // are the same
    assert_int_eq(rd2, fd_dup_to(rd2, rd2));
    assert_int_eq(O_RDONLY | O_NONBLOCK, fd_flags(rd2));
    assert_int_eq(rd2, fd_dup_to(rd, rd2));
    assert_int_eq(O_RDONLY, fd_flags(rd2));


    // A new descriptor with the number of a closed one has no flags
    assert_int_eq(0, fd_setflags(rd2, FD_FOP_ADD, SLOT_FLAGS));
    assert_ok(fd_close(rd2));
    assert_int_eq(-1, fd_flags(rd2));
    assert_int_eq(rd2, fd_dup(rd, rd2));
    assert_int_eq(O_RDONLY, fd_flags(rd2));


    // O_APPEND is a flag of the I/O channel and thus shared
    assert_int_eq(0, fd_setflags(rd, FD_FOP_ADD, O_APPEND));
    assert_int_eq(O_RDONLY | O_APPEND, fd_flags(rd2));

    assert_ok(fd_close(rd));
    assert_ok(fd_close(rd2));
    assert_ok(fd_close(wr));


    // The flags may be set at open time
    const int fd = fs_open(NULL, "/dev/null", O_RDONLY | O_NONBLOCK);
    assert_int_ge(0, fd);
    assert_int_eq(O_RDONLY | O_NONBLOCK, fd_flags(fd));
    assert_int_eq(O_NONBLOCK, fd_setflags(fd, FD_FOP_REMOVE, O_NONBLOCK));
    assert_int_eq(O_RDONLY, fd_flags(fd));
    assert_ok(fd_close(fd));
}


////////////////////////////////////////////////////////////////////////////////
// fd_share_test

// Parent and child share the read end of a pipe but not its O_NONBLOCK flag
void fd_share_test(int argc, char *argv[])
{
    int fds[2];
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    proc_spawnres_t res;
    proc_waitres_t ps;
    const char* argv2[3];

    argv2[0] = "ctest";
    argv2[1] = "fd_share_child";
    argv2[2] = NULL;

    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that a child
    // has terminated
    assert_ok(sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, vcpu_id(vcpu_self())));

    assert_ok(pipe_create(fds));
    assert_int_eq(0, fd_setflags(fds[PIPE_FD_READ], FD_FOP_ADD, O_NONBLOCK));

    assert_ok(proc_spawnattr_init(&attr));
    assert_ok(proc_spawn_actions_init(&actions));
    assert_ok(proc_spawn_actions_share_stdio(&actions));
    assert_ok(proc_spawn_actions_share_fd(&actions, fds[PIPE_FD_READ], CHILD_FD));
    assert_ok(proc_spawn(NULL, CTEST_PATH, argv2, NULL, &attr, &actions, &res));
    assert_ok(proc_spawn_actions_destroy(&actions));
    assert_ok(proc_spawnattr_destroy(&attr));

    // Give the child enough time to block in its read
    delay_ms(1000);
    assert_int_eq(O_NONBLOCK, fd_setflags(fds[PIPE_FD_READ], FD_FOP_REMOVE, O_NONBLOCK));
    assert_ssize_eq(1, fd_write(fds[PIPE_FD_WRITE], "x", 1));

    assert_ok(proc_wait(WAIT_FOR_TERMINATED, WAIT_PID, res.pid, 0, &ps));
    assert_int_eq(WAIT_REASON_EXITED, ps.reason);
    assert_int_eq(0, ps.u.status);

    // The child has turned O_NONBLOCK on for its own descriptor
    assert_int_eq(O_RDONLY, fd_flags(fds[PIPE_FD_READ]));

    assert_ok(fd_close(fds[PIPE_FD_READ]));
    assert_ok(fd_close(fds[PIPE_FD_WRITE]));
    assert_ok(sig_route(SIG_ROUTE_DEL, SIG_CHILD, SIG_TARGET_VCPU, vcpu_id(vcpu_self())));
}

// Runs in the process that fd_share_test() creates
void fd_share_child_test(int argc, char *argv[])
{
    char b = 0;

    require_args(2, argc);
    assert_int_eq(O_RDONLY, fd_flags(CHILD_FD));
    assert_ssize_eq(1, fd_read(CHILD_FD, &b, 1));
    assert_char_eq('x', b);

    assert_int_eq(0, fd_setflags(CHILD_FD, FD_FOP_ADD, O_NONBLOCK));
    expect_would_block(CHILD_FD);
}


////////////////////////////////////////////////////////////////////////////////
// fd_exec_test

// The descriptors that survive an exec lose their descriptor flags. Replaces this
// process. The new image prints the final "ok"
void fd_exec_test(int argc, char *argv[])
{
    int fds[2];
    char rd[12], wr[12];
    const char* argv2[5];

    assert_ok(pipe_create(fds));
    assert_int_eq(0, fd_setflags(fds[PIPE_FD_READ], FD_FOP_ADD, SLOT_FLAGS));
    assert_int_eq(0, fd_setflags(fds[PIPE_FD_WRITE], FD_FOP_ADD, O_NONBLOCK));
    sprintf(rd, "%d", fds[PIPE_FD_READ]);
    sprintf(wr, "%d", fds[PIPE_FD_WRITE]);

    argv2[0] = "ctest";
    argv2[1] = "fd_exec_child";
    argv2[2] = rd;
    argv2[3] = wr;
    argv2[4] = NULL;


    // A failed exec changes nothing
    errno = 0;
    assert_int_eq(-1, proc_exec(NULL, "/Users/admin/does_not_exist", argv2, NULL));
    assert_int_eq(ENOENT, errno);
    assert_int_eq(O_RDONLY | SLOT_FLAGS, fd_flags(fds[PIPE_FD_READ]));
    assert_int_eq(O_WRONLY | O_NONBLOCK, fd_flags(fds[PIPE_FD_WRITE]));


    proc_exec(NULL, CTEST_PATH, argv2, NULL);
    assert_true(false);
}

// Runs in the process image that fd_exec_test() creates
void fd_exec_child_test(int argc, char *argv[])
{
    char b;

    require_args(4, argc);
    const int rd = atoi(argv[2]);
    const int wr = atoi(argv[3]);

    for (int fd = FD_STDIN; fd <= FD_STDERR; fd++) {
        const fd_flags_t flags = fd_flags(fd);

        assert_true(flags != -1);
        assert_int_eq(0, flags & SLOT_FLAGS);
    }

    // The read end has survived and the write end was closed. Thus we get an EOF
    assert_int_eq(O_RDONLY, fd_flags(rd));
    errno = 0;
    assert_int_eq(-1, fd_flags(wr));
    assert_int_eq(EBADF, errno);
    assert_ssize_eq(0, fd_read(rd, &b, 1));
    assert_ok(fd_close(rd));
}
