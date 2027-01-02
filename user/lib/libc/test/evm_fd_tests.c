// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/atomic.h>
#include <ext/nanotime.h>
#include <kpi/hid_keys.h>
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/hid.h>
#include <serena/pipe.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>
#include <serena/process.h>
#include <serena/tty.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"

#define CTEST_PATH      "/Volumes/FD1/ctest"
#define PIPE_CAPACITY   1024
#define WAITER_COUNT    4


static char gBuf[PIPE_CAPACITY];
static char gTrash[PIPE_CAPACITY];

static void delay_ms(int ms)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dly);
}

static long now_ms(void)
{
    nanotime_t now;

    clock_time(CLOCK_MONOTONIC, &now);
    return (long)nanotime_ms(&now);
}

static void start_vcpu(vcpu_func_t _Nonnull func, void* _Nullable arg)
{
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    assert_not_null(vcpu_acquire(func, arg, &attr));
    vcpu_attr_destroy(&attr);
}

static int change_fd(int d, int op, int fd, unsigned int events, size_t minRead, size_t minWrite, void* _Nullable context)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = op;
    chg.type = EVM_SRC_FD;
    chg.id = fd;
    chg.events = events;
    chg.min_read = minRead;
    chg.min_write = minWrite;
    chg.context = context;
    chg.flags = (op == EVM_OP_ADD) ? EVM_FLAG_ONESHOT : 0;
    errno = 0;
    return evm_cntl(d, &chg, 1);
}

// The context of a registration is &gBuf[fd]
static void add_fd(int d, int fd, unsigned int events)
{
    assert_int_eq(1, change_fd(d, EVM_OP_ADD, fd, events, 0, 0, &gBuf[fd]));
}

static int add_fd_flags(int d, int fd, unsigned int events, unsigned int flags)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = EVM_OP_ADD;
    chg.type = EVM_SRC_FD;
    chg.id = fd;
    chg.flags = flags;
    chg.events = events;
    chg.context = &gBuf[fd];
    errno = 0;
    return evm_cntl(d, &chg, 1);
}

static void add_fd_fails(int d, int fd, unsigned int events, size_t minRead, size_t minWrite, int err)
{
    assert_int_eq(-1, change_fd(d, EVM_OP_ADD, fd, events, minRead, minWrite, NULL));
    assert_int_eq(err, errno);
}

static void enable_fd(int d, int fd)
{
    assert_int_eq(1, change_fd(d, EVM_OP_ENABLE, fd, 0, 0, 0, NULL));
}

static void remove_fd(int d, int fd)
{
    assert_int_eq(1, change_fd(d, EVM_OP_REMOVE, fd, 0, 0, 0, NULL));
}

static void not_registered(int d, int fd)
{
    assert_int_eq(-1, change_fd(d, EVM_OP_ENABLE, fd, 0, 0, 0, NULL));
    assert_int_eq(ENOENT, errno);
}

static void check_event(const evm_event_t* _Nonnull evt, int fd, unsigned int events, long nReadable, long nWritable)
{
    assert_int_eq(EVM_SRC_FD, evt->type);
    assert_int_eq(fd, evt->id);
    assert_uint_eq(events, evt->events);
    assert_long_eq(nReadable, evt->data[0]);
    assert_long_eq(nWritable, evt->data[1]);
    assert_ptr_eq((void*)&gBuf[fd], evt->context);
}

// Expects that exactly this event is available right now
static void expect_event(int d, int fd, unsigned int events, long nReadable, long nWritable)
{
    evm_event_t evt[2];

    assert_int_eq(1, evm_wait(d, evt, 2, 0, NULL, 0, &NANOTIME_ZERO));
    check_event(&evt[0], fd, events, nReadable, nWritable);
}

static void expect_nothing(int d)
{
    evm_event_t evt;

    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, 1, 0, NULL, 0, &NANOTIME_ZERO));
    assert_int_eq(ETIMEDOUT, errno);
}

static void put(int fd, size_t nbytes)
{
    assert_ssize_eq((ssize_t)nbytes, fd_write(fd, gBuf, nbytes));
}

static void take(int fd, size_t nbytes)
{
    assert_ssize_eq((ssize_t)nbytes, fd_read(fd, gTrash, nbytes));
}

static int make_monitor(void)
{
    const int d = evm_create(4);

    assert_int_ge(3, d);
    return d;
}


////////////////////////////////////////////////////////////////////////////////
// evm_pipe_test

typedef struct delayed_op {
    int     fd;
    size_t  nbytes;     // 0 -> close
} delayed_op_t;

static void delayed_writer(void* _Nullable arg)
{
    const delayed_op_t* op = arg;

    delay_ms(200);
    if (op->nbytes > 0) {
        put(op->fd, op->nbytes);
    }
    else {
        assert_ok(fd_close(op->fd));
    }
}

static void delayed_reader(void* _Nullable arg)
{
    const delayed_op_t* op = arg;

    delay_ms(200);
    take(op->fd, op->nbytes);
}

void evm_pipe_test(int argc, char *argv[])
{
    static delayed_op_t op;
    evm_event_t evt[4];
    int fds[2];

    const int d = make_monitor();


    // Readable. Reported once and again after an enable if there is still data
    assert_ok(pipe_create(fds));
    add_fd(d, fds[0], FD_EVT_READABLE);
    expect_nothing(d);
    put(fds[1], 10);
    expect_event(d, fds[0], FD_EVT_READABLE, 10, 0);
    expect_nothing(d);
    put(fds[1], 1);
    expect_nothing(d);
    take(fds[0], 4);
    enable_fd(d, fds[0]);
    expect_event(d, fds[0], FD_EVT_READABLE, 7, 0);
    take(fds[0], 7);
    enable_fd(d, fds[0]);
    expect_nothing(d);
    enable_fd(d, fds[0]);
    expect_nothing(d);


    // Somebody else has emptied the pipe before the event is delivered
    put(fds[1], 5);
    take(fds[0], 5);
    expect_nothing(d);


    // Wakes up a waiter
    op.fd = fds[1];
    op.nbytes = 3;
    start_vcpu(delayed_writer, &op);
    assert_int_eq(1, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    check_event(&evt[0], fds[0], FD_EVT_READABLE, 3, 0);
    take(fds[0], 3);


    // Writable. The default threshold is PIPE_BUF
    add_fd(d, fds[1], FD_EVT_WRITABLE);
    expect_event(d, fds[1], FD_EVT_WRITABLE, 0, PIPE_CAPACITY);
    put(fds[1], PIPE_CAPACITY);
    enable_fd(d, fds[1]);
    expect_nothing(d);
    take(fds[0], PIPE_BUF - 1);
    expect_nothing(d);
    take(fds[0], 1);
    expect_event(d, fds[1], FD_EVT_WRITABLE, 0, PIPE_BUF);
    put(fds[1], PIPE_BUF);
    enable_fd(d, fds[1]);
    op.fd = fds[0];
    op.nbytes = PIPE_CAPACITY;
    start_vcpu(delayed_reader, &op);
    assert_int_eq(1, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    check_event(&evt[0], fds[1], FD_EVT_WRITABLE, 0, PIPE_CAPACITY);


    // Both ends at the same time
    put(fds[1], 1);
    enable_fd(d, fds[0]);
    enable_fd(d, fds[1]);
    assert_int_eq(2, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    check_event(&evt[0], fds[0], FD_EVT_READABLE, 1, 0);
    check_event(&evt[1], fds[1], FD_EVT_WRITABLE, 0, PIPE_CAPACITY - 1);
    enable_fd(d, fds[0]);
    enable_fd(d, fds[1]);
    assert_int_eq(1, evm_wait(d, evt, 1, 0, NULL, 0, NULL));
    assert_int_eq(1, evm_wait(d, evt, 1, 0, NULL, 0, NULL));
    expect_nothing(d);


    // Hangup. Closing the write end removes its registration
    enable_fd(d, fds[0]);
    enable_fd(d, fds[1]);
    assert_ok(fd_close(fds[1]));
    not_registered(d, fds[1]);
    expect_event(d, fds[0], FD_EVT_READABLE | FD_EVT_HANGUP, 1, 0);
    take(fds[0], 1);
    enable_fd(d, fds[0]);
    expect_event(d, fds[0], FD_EVT_HANGUP, 0, 0);
    enable_fd(d, fds[0]);
    expect_event(d, fds[0], FD_EVT_HANGUP, 0, 0);
    assert_ssize_eq(0, fd_read(fds[0], gBuf, 1));
    assert_ok(fd_close(fds[0]));


    // A hangup is reported even if nobody has asked for anything. It wakes up a waiter
    assert_ok(pipe_create(fds));
    add_fd(d, fds[0], 0);
    put(fds[1], 1);
    expect_nothing(d);
    op.fd = fds[1];
    op.nbytes = 0;
    start_vcpu(delayed_writer, &op);
    assert_int_eq(1, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    check_event(&evt[0], fds[0], FD_EVT_HANGUP, 1, 0);
    assert_ok(fd_close(fds[0]));


    // Error
    assert_ok(pipe_create(fds));
    add_fd(d, fds[1], 0);
    expect_nothing(d);
    op.fd = fds[0];
    start_vcpu(delayed_writer, &op);
    assert_int_eq(1, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    check_event(&evt[0], fds[1], FD_EVT_ERROR, 0, 0);
    remove_fd(d, fds[1]);
    add_fd(d, fds[1], FD_EVT_WRITABLE);
    expect_event(d, fds[1], FD_EVT_ERROR, 0, 0);
    assert_ok(fd_close(fds[1]));


    // An event and a custom event
    assert_ok(pipe_create(fds));
    add_fd(d, fds[0], FD_EVT_READABLE);
    put(fds[1], 1);
    assert_ok(evm_post(d, 1, 2, 3));
    assert_int_eq(2, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    check_event(&evt[0], fds[0], FD_EVT_READABLE, 1, 0);
    assert_int_eq(EVM_SRC_CUSTOM, evt[1].type);


    // Closing the monitor leaves the pipe alone
    enable_fd(d, fds[0]);
    assert_ok(fd_close(d));
    put(fds[1], 1);
    take(fds[0], 2);
    assert_ok(fd_close(fds[0]));
    assert_ok(fd_close(fds[1]));
}


////////////////////////////////////////////////////////////////////////////////
// evm_threshold_test

void evm_threshold_test(int argc, char *argv[])
{
    evm_event_t evt;
    int fds[2];

    const int d = make_monitor();
    assert_ok(pipe_create(fds));

    // Bigger than the capacity
    add_fd_fails(d, fds[0], FD_EVT_READABLE, PIPE_CAPACITY + 1, 0, EINVAL);
    add_fd_fails(d, fds[1], FD_EVT_WRITABLE, 0, PIPE_CAPACITY + 1, EINVAL);


    // Reading
    assert_int_eq(1, change_fd(d, EVM_OP_ADD, fds[0], FD_EVT_READABLE, 100, 0, &gBuf[fds[0]]));
    put(fds[1], 99);
    expect_nothing(d);
    put(fds[1], 1);
    expect_event(d, fds[0], FD_EVT_READABLE, 100, 0);
    take(fds[0], 1);
    enable_fd(d, fds[0]);
    expect_nothing(d);
    put(fds[1], 1);
    expect_event(d, fds[0], FD_EVT_READABLE, 100, 0);
    take(fds[0], 100);


    // Writing
    assert_int_eq(1, change_fd(d, EVM_OP_ADD, fds[1], FD_EVT_WRITABLE, 0, PIPE_CAPACITY, &gBuf[fds[1]]));
    expect_event(d, fds[1], FD_EVT_WRITABLE, 0, PIPE_CAPACITY);
    put(fds[1], 2);
    enable_fd(d, fds[1]);
    expect_nothing(d);
    take(fds[0], 1);
    expect_nothing(d);
    take(fds[0], 1);
    expect_event(d, fds[1], FD_EVT_WRITABLE, 0, PIPE_CAPACITY);


    // The threshold doesn't matter anymore after a hangup
    enable_fd(d, fds[0]);
    put(fds[1], 7);
    expect_nothing(d);
    assert_ok(fd_close(fds[1]));
    expect_event(d, fds[0], FD_EVT_READABLE | FD_EVT_HANGUP, 7, 0);
    assert_ok(fd_close(fds[0]));


    // The registrations of the two ends are independent of each other
    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, 1, 0, NULL, 0, &NANOTIME_ZERO));
    assert_int_eq(ETIMEDOUT, errno);
    assert_ok(fd_close(d));
}


////////////////////////////////////////////////////////////////////////////////
// evm_fd_test

static int              gMonitor;
static volatile bool    gIsDone;

// Expects that the monitor is closed before an event arrives
static void idle_waiter(void* _Nullable arg)
{
    evm_event_t evt;

    errno = 0;
    assert_int_eq(-1, evm_wait(gMonitor, &evt, 1, 0, NULL, 0, NULL));
    assert_int_eq(EBADF, errno);
    gIsDone = true;
}

static int spawn_child(const char* _Nonnull mode, const proc_spawn_actions_t* _Nonnull actions, pid_t* _Nonnull pid)
{
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv2[4];

    argv2[0] = "ctest";
    argv2[1] = "evm_fd_child";
    argv2[2] = mode;
    argv2[3] = NULL;

    assert_ok(proc_spawnattr_init(&attr));
    proc_spawnattr_setobserved(&attr, true);
    const int r = proc_spawn(NULL, CTEST_PATH, argv2, NULL, &attr, actions, &res);
    assert_ok(proc_spawnattr_destroy(&attr));

    *pid = (r == 0) ? res.pid : 0;
    return r;
}

static void expect_exit(pid_t pid)
{
    proc_childstate_t ps;

    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_EXITED, ps.reason);
    assert_int_eq(0, ps.u.status);
}

// Registrations belong to a descriptor
void evm_fd_test(int argc, char *argv[])
{
    proc_spawn_actions_t actions;
    evm_change_t chg[3];
    evm_event_t evt[4];
    int fds[2];
    pid_t pid;

    const int d = make_monitor();
    const int d2 = make_monitor();
    assert_ok(pipe_create(fds));


    // Things that can't be registered
    const int file = fs_open(NULL, CTEST_PATH, O_RDONLY);
    assert_int_ge(0, file);
    add_fd_fails(d, file, FD_EVT_READABLE, 0, 0, EINVAL);
    assert_ok(fd_close(file));
    add_fd_fails(d, file, FD_EVT_READABLE, 0, 0, EBADF);
    add_fd_fails(d, -1, FD_EVT_READABLE, 0, 0, EBADF);
    add_fd_fails(d, d, FD_EVT_READABLE, 0, 0, EINVAL);
    add_fd_fails(d, d2, FD_EVT_READABLE, 0, 0, EINVAL);
    add_fd_fails(d, fds[0], FD_EVT_WRITABLE, 0, 0, EBADF);
    add_fd_fails(d, fds[1], FD_EVT_READABLE, 0, 0, EBADF);
    add_fd_fails(d, fds[0], 0x8000, 0, 0, EINVAL);


    // Add and remove
    add_fd(d, fds[0], FD_EVT_READABLE);
    add_fd_fails(d, fds[0], FD_EVT_READABLE, 0, 0, EEXIST);
    put(fds[1], 1);
    remove_fd(d, fds[0]);
    expect_nothing(d);
    not_registered(d, fds[0]);
    add_fd(d, fds[0], FD_EVT_READABLE);
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);


    // The changes before the one that fails are applied
    memset(chg, 0, sizeof(chg));
    chg[0].op = EVM_OP_REMOVE;
    chg[0].type = EVM_SRC_FD;
    chg[0].id = fds[0];
    chg[1] = chg[0];
    chg[2] = chg[0];
    chg[2].op = EVM_OP_ADD;
    assert_int_eq(1, evm_cntl(d, chg, 3));
    not_registered(d, fds[0]);


    // Every monitor receives the event
    add_fd(d, fds[0], FD_EVT_READABLE);
    add_fd(d2, fds[0], FD_EVT_READABLE);
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);
    expect_event(d2, fds[0], FD_EVT_READABLE, 1, 0);
    enable_fd(d, fds[0]);
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);
    expect_nothing(d2);
    remove_fd(d2, fds[0]);


    // Two descriptors for the same pipe end have their own registrations
    const int dupfd = fd_dup(fds[0], 10);
    assert_int_ge(10, dupfd);
    not_registered(d, dupfd);
    add_fd(d, dupfd, FD_EVT_READABLE);
    enable_fd(d, fds[0]);
    assert_int_eq(2, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    enable_fd(d, fds[0]);
    enable_fd(d, dupfd);
    assert_ok(fd_close(fds[0]));
    not_registered(d, fds[0]);
    expect_event(d, dupfd, FD_EVT_READABLE, 1, 0);


    // Dup-to removes the registration of the descriptor that it replaces in all
    // monitors. The write end belongs to the second monitor
    const int null = fs_open(NULL, "/dev/null", O_RDWR);
    assert_int_ge(0, null);
    enable_fd(d, dupfd);
    add_fd(d2, dupfd, FD_EVT_READABLE);
    add_fd(d2, fds[1], 0);
    assert_int_eq(dupfd, fd_dup_to(null, dupfd));
    not_registered(d, dupfd);
    not_registered(d2, dupfd);
    expect_nothing(d);
    expect_event(d2, fds[1], FD_EVT_ERROR, 0, 0);
    assert_ok(fd_close(dupfd));
    assert_ok(fd_close(null));
    assert_ok(fd_close(fds[1]));


    // Replacing a descriptor with itself changes nothing
    assert_ok(pipe_create(fds));
    add_fd(d, fds[0], FD_EVT_READABLE);
    assert_int_eq(fds[0], fd_dup_to(fds[0], fds[0]));
    put(fds[1], 1);
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);
    enable_fd(d, fds[0]);


    // Passing a descriptor removes its registration. The child reads the byte that is
    // in the pipe and the parent sees that nobody is left who could read more
    add_fd(d, fds[1], 0);
    assert_ok(proc_spawn_actions_init(&actions));
    assert_ok(proc_spawn_actions_share_stdio(&actions));
    assert_ok(proc_spawn_actions_pass_fd(&actions, fds[0], 5));
    assert_ok(spawn_child("read", &actions, &pid));
    assert_ok(proc_spawn_actions_destroy(&actions));
    not_registered(d, fds[0]);
    assert_int_eq(1, evm_wait(d, evt, 4, 0, NULL, 0, NULL));
    check_event(&evt[0], fds[1], FD_EVT_ERROR, 0, 0);
    expect_exit(pid);
    assert_ok(fd_close(fds[1]));


    // Closing or removing a descriptor while somebody waits doesn't disturb the waiter
    gMonitor = d;
    gIsDone = false;
    start_vcpu(idle_waiter, NULL);
    delay_ms(100);
    for (int i = 0; i < 10; i++) {
        assert_ok(pipe_create(fds));
        add_fd(d, fds[0], FD_EVT_READABLE);
        delay_ms(20);
        if ((i & 1) == 0) {
            remove_fd(d, fds[0]);
        }
        assert_ok(fd_close(fds[0]));
        assert_ok(fd_close(fds[1]));
    }
    delay_ms(100);
    assert_false(gIsDone);
    assert_ok(fd_close(d));
    delay_ms(500);
    assert_true(gIsDone);
    assert_ok(fd_close(d2));
}

// Runs in the processes that the tests create
void evm_fd_child_test(int argc, char *argv[])
{
    char b;

    if (argc != 3) {
        puts("This test is executed by the other evm tests");
        exit(1);
    }

    if (!strcmp(argv[2], "read")) {
        assert_ssize_eq(1, fd_read(5, &b, 1));
        return;
    }

    // Echo every byte until the other side closes the pipe
    while (fd_read(5, &b, 1) == 1) {
        assert_ssize_eq(1, fd_write(6, &b, 1));
    }
}


////////////////////////////////////////////////////////////////////////////////
// evm_fd_mt_test

#define MESSAGE_COUNT   5000
#define MESSAGE_PIPES   3

static volatile int     gDoneCount;
static volatile int     gByteCount[WAITER_COUNT];
static int              gPipes[MESSAGE_PIPES][2];

// Several vcpus serve the same descriptors. Only one of them receives an event for a
// descriptor until the descriptor is enabled again
static volatile int     gInUse[MESSAGE_PIPES];

static void message_reader(void* _Nullable arg)
{
    const int self = (int)arg;
    evm_event_t evt;
    char buf[16];

    while (evm_wait(gMonitor, &evt, 1, 0, NULL, 0, NULL) == 1) {
        const int idx = (int)evt.context;

        assert_int_eq(gPipes[idx][0], evt.id);
        assert_uint_eq(FD_EVT_READABLE, evt.events);
        assert_int_eq(0, gInUse[idx]);
        gInUse[idx] = 1;

        // Doesn't always read everything
        const ssize_t nread = fd_read(evt.id, buf, sizeof(buf));
        assert_ssize_ge(1, nread);
        gByteCount[self] += nread;

        gInUse[idx] = 0;
        enable_fd(gMonitor, evt.id);
    }
    assert_int_eq(EBADF, errno);
    gDoneCount++;
}

static int byte_count(void)
{
    int sum = 0;

    for (int i = 0; i < WAITER_COUNT; i++) {
        sum += gByteCount[i];
    }
    return sum;
}

void evm_fd_mt_test(int argc, char *argv[])
{
    gMonitor = make_monitor();

    for (int i = 0; i < MESSAGE_PIPES; i++) {
        assert_ok(pipe_create(gPipes[i]));
        assert_int_eq(0, fd_setflags(gPipes[i][0], FD_FOP_ADD, O_NONBLOCK) & O_NONBLOCK);
        assert_int_eq(1, change_fd(gMonitor, EVM_OP_ADD, gPipes[i][0], FD_EVT_READABLE, 0, 0, (void*)i));
    }
    for (int i = 0; i < WAITER_COUNT; i++) {
        start_vcpu(message_reader, (void*)i);
    }

    int expected = 0;
    for (int i = 0; i < MESSAGE_COUNT; i++) {
        const int n = 1 + (i % 23);

        put(gPipes[i % MESSAGE_PIPES][1], n);
        expected += n;
    }

    // An event that gets lost would leave data behind
    for (int i = 0; i < 500 && byte_count() < expected; i++) {
        delay_ms(20);
    }
    assert_int_eq(expected, byte_count());

    delay_ms(200);
    assert_ok(fd_close(gMonitor));
    delay_ms(1000);
    assert_int_eq(WAITER_COUNT, gDoneCount);
}


////////////////////////////////////////////////////////////////////////////////
// evm_reopen_test

#define REOPEN_COUNT    1000

static volatile int gGeneration;
static volatile int gEventCount;
static volatile int gStaleCount;

static void reopen_waiter(void* _Nullable arg)
{
    evm_event_t evt;

    while (evm_wait(gMonitor, &evt, 1, 0, NULL, 0, NULL) == 1) {
        // The context is the number of bytes that this generation has written. An event
        // that mixes up the generations would show the wrong number of bytes
        const int gen = (int)evt.context;
        const long nbytes = 1 + (gen % 100);

        assert_uint_eq(FD_EVT_READABLE, evt.events);
        assert_long_eq(nbytes, evt.data[0]);
        if (gen != gGeneration) {
            // The event was already on its way to us when the pipe was closed
            gStaleCount++;
        }
        gEventCount++;
    }
    assert_int_eq(EBADF, errno);
    gDoneCount++;
}

// Closes descriptors at any point in time and uses the same number for a new pipe
void evm_reopen_test(int argc, char *argv[])
{
    int fds[2], first_fd = -1;

    gMonitor = make_monitor();
    for (int i = 0; i < WAITER_COUNT; i++) {
        start_vcpu(reopen_waiter, NULL);
    }

    for (int i = 0; i < REOPEN_COUNT; i++) {
        gGeneration = i;
        assert_ok(pipe_create(fds));
        if (first_fd == -1) {
            first_fd = fds[0];
        }
        assert_int_eq(first_fd, fds[0]);

        // Half of the pipes are ready before they are registered
        if ((i & 1) == 0) {
            put(fds[1], 1 + (i % 100));
        }
        assert_int_eq(1, change_fd(gMonitor, EVM_OP_ADD, fds[0], FD_EVT_READABLE, 0, 0, (void*)i));
        if ((i & 1) != 0) {
            put(fds[1], 1 + (i % 100));
        }

        if ((i % 3) == 0) {
            vcpu_yield();
        }
        else if ((i % 50) == 1) {
            delay_ms(10);
        }

        // The read end goes first. The waiters must never see a hangup
        assert_ok(fd_close(fds[0]));
        assert_ok(fd_close(fds[1]));
    }

    delay_ms(200);
    printf("%d of %d events delivered, %d of them late\n", gEventCount, REOPEN_COUNT, gStaleCount);
    assert_int_ge(1, gEventCount);
    assert_ok(fd_close(gMonitor));
    delay_ms(1000);
    assert_int_eq(WAITER_COUNT, gDoneCount);
}


////////////////////////////////////////////////////////////////////////////////
// evm_term_test

#define OUTPUT_CAPACITY 2048

void evm_term_test(int argc, char *argv[])
{
    char path[16], buf[600];
    evm_event_t evt;
    proc_basic_info_t info;

    const int d = make_monitor();
    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    const int app = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app);


    // Hot keys are only active if there is a foreground process group
    assert_ok(proc_info(proc_self(), PROC_INFO_BASIC, &info));
    assert_ok(tty_setforeground(app, info.pgrp));


    add_fd_fails(d, app, FD_EVT_READABLE, 10, 0, EINVAL);
    add_fd_fails(d, ctl, FD_EVT_WRITABLE, 0, 0, EINVAL);


    // Input
    add_fd(d, app, FD_EVT_READABLE);
    expect_nothing(d);
    put(app, 1);
    expect_nothing(d);
    take(ctl, 1);
    assert_ssize_eq(3, fd_write(ctl, "abc", 3));
    expect_event(d, app, FD_EVT_READABLE, 3, OUTPUT_CAPACITY);
    take(app, 3);
    enable_fd(d, app);
    expect_nothing(d);


    // EOF. Readable with 0 bytes means EOF
    assert_ssize_eq(3, fd_write(ctl, "de\004", 3));
    expect_event(d, app, FD_EVT_READABLE, 2, OUTPUT_CAPACITY);
    take(app, 2);
    enable_fd(d, app);
    expect_event(d, app, FD_EVT_READABLE, 0, OUTPUT_CAPACITY);
    assert_ssize_eq(0, fd_read(app, buf, sizeof(buf)));
    enable_fd(d, app);
    expect_nothing(d);
    remove_fd(d, app);


    // Output
    add_fd(d, ctl, FD_EVT_READABLE);
    expect_nothing(d);
    assert_ssize_eq(5, fd_write(app, "hello", 5));
    expect_event(d, ctl, FD_EVT_READABLE, 5, 0);
    take(ctl, 5);
    enable_fd(d, ctl);
    expect_nothing(d);


    // Paused output (Ctrl-S) isn't available until it is resumed (Ctrl-Q)
    assert_ssize_eq(1, fd_write(ctl, "\023", 1));
    assert_ssize_eq(5, fd_write(app, "world", 5));
    expect_nothing(d);
    assert_ssize_eq(1, fd_write(ctl, "\021", 1));
    expect_event(d, ctl, FD_EVT_READABLE, 5, 0);
    take(ctl, 5);
    remove_fd(d, ctl);


    // Full output buffer
    add_fd(d, app, FD_EVT_WRITABLE);
    expect_event(d, app, FD_EVT_WRITABLE, 0, OUTPUT_CAPACITY);
    put(app, PIPE_CAPACITY);
    put(app, PIPE_CAPACITY);
    enable_fd(d, app);
    expect_nothing(d);
    take(ctl, 100);
    expect_nothing(d);
    take(ctl, 412);
    expect_event(d, app, FD_EVT_WRITABLE, 0, 512);
    enable_fd(d, app);
    expect_event(d, app, FD_EVT_WRITABLE, 0, 512);
    put(app, 512);
    enable_fd(d, app);
    expect_nothing(d);
    assert_ok(tty_discard(app, TTY_DISCARD_OUTPUT));
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, &NANOTIME_ZERO));
    assert_uint_eq(FD_EVT_WRITABLE, evt.events);
    remove_fd(d, app);


    // Hangup. The pending input is still readable
    add_fd(d, app, FD_EVT_READABLE | FD_EVT_WRITABLE);
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, &NANOTIME_ZERO));
    assert_uint_eq(FD_EVT_WRITABLE, evt.events);
    assert_ssize_eq(2, fd_write(ctl, "xy", 2));
    assert_ok(fd_close(ctl));
    enable_fd(d, app);
    expect_event(d, app, FD_EVT_READABLE | FD_EVT_HANGUP, 2, 0);
    assert_ssize_eq(2, fd_read(app, buf, sizeof(buf)));
    enable_fd(d, app);
    expect_event(d, app, FD_EVT_HANGUP, 0, 0);
    assert_ssize_eq(0, fd_read(app, buf, sizeof(buf)));
    assert_ok(fd_close(app));
    assert_ok(fd_close(d));
}


////////////////////////////////////////////////////////////////////////////////
// evm_hid_test

#define HID_SECONDS 5

// Counts the key repeats of a key that the user holds down. Returns when the key is
// released or after some time
static int count_repeats(int fd, int d, long* _Nonnull pOutMillis)
{
    hid_event_t he;
    evm_event_t evt;
    long t0 = 0;
    int count = 0;
    bool isDone = false;

    // Drop the return key with which the test was started
    delay_ms(500);
    assert_int_ge(0, fd_cntl(fd, HID_CMD_FLUSH_EVENTS));

    while (!isDone) {
        if (d >= 0) {
            enable_fd(d, fd);
            assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
            assert_uint_eq(FD_EVT_READABLE, evt.events);
            assert_true(evt.data[0] >= (intptr_t)sizeof(hid_event_t));
        }

        const ssize_t nread = fd_read(fd, &he, sizeof(he));
        if (nread < 0) {
            assert_int_eq(EAGAIN, errno);
            continue;
        }
        assert_ssize_eq(sizeof(he), nread);

        if (he.type == HID_EVENT_KEY_DOWN && he.data.key.keyCode == KEY_A) {
            if (!he.data.key.isRepeat) {
                t0 = now_ms();
                count = 0;
            }
            else {
                count++;
                isDone = (now_ms() - t0 >= HID_SECONDS * 1000);
            }
        }
        else if (he.type == HID_EVENT_KEY_UP && he.data.key.keyCode == KEY_A && t0 > 0) {
            isDone = true;
        }
    }

    *pOutMillis = now_ms() - t0;
    return count;
}

static void wait_for_key(int fd, int type)
{
    hid_event_t he;

    do {
        assert_ssize_eq(sizeof(he), fd_read(fd, &he, sizeof(he)));
    } while (he.type != type || he.data.key.keyCode != KEY_A);
}

void evm_hid_test(int argc, char *argv[])
{
    evm_event_t evt;
    hid_event_t he;
    long ms1, ms2;
    int count = 0;

    const int d = make_monitor();
    const int fd = fs_open(NULL, "/dev/hid", O_RDWR);
    assert_int_ge(0, fd);

    printf("Hold down the 'a' key for %d seconds (blocking read)\n", HID_SECONDS);
    const int n1 = count_repeats(fd, -1, &ms1);
    printf("%d repeats in %ldms\n", n1, ms1);


    // Same speed with a monitor
    add_fd_fails(d, fd, FD_EVT_WRITABLE, 0, 0, EINVAL);
    add_fd(d, fd, FD_EVT_READABLE);
    assert_int_eq(0, fd_setflags(fd, FD_FOP_ADD, O_NONBLOCK) & O_NONBLOCK);
    printf("Release the key and hold it down again for %d seconds (monitor)\n", HID_SECONDS);
    const int n2 = count_repeats(fd, d, &ms2);
    printf("%d repeats in %ldms\n", n2, ms2);
    if (ms1 >= HID_SECONDS * 1000 && ms2 >= HID_SECONDS * 1000) {
        assert_true(n2 >= n1 - 2 && n2 <= n1 + 2);
    }
    else {
        puts("The key was released too early. Not compared");
    }


    // Repeats don't pile up while nobody is reading. There is at most one that is due
    // when we start to read again
    puts("Release the key and hold it down again until the test says stop");
    delay_ms(1000);
    assert_int_ge(0, fd_cntl(fd, HID_CMD_FLUSH_EVENTS));
    enable_fd(d, fd);
    do {
        assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
        while (fd_read(fd, &he, sizeof(he)) == sizeof(he)) {
            if (he.type == HID_EVENT_KEY_DOWN && he.data.key.keyCode == KEY_A && !he.data.key.isRepeat) {
                count = 1;
            }
        }
        enable_fd(d, fd);
    } while (count == 0);

    delay_ms(HID_SECONDS * 1000);
    count = 0;
    while (fd_read(fd, &he, sizeof(he)) == sizeof(he)) {
        if (he.type == HID_EVENT_KEY_DOWN && he.data.key.isRepeat) {
            count++;
        }
    }
    printf("stop. %d repeat(s) pending\n", count);
    assert_true(count <= 1);


    // The events belong to the reader that was opened last
    puts("Release the key and press 'a' once");
    delay_ms(1000);
    const int fd2 = fs_open(NULL, "/dev/hid", O_RDONLY);
    assert_int_ge(0, fd2);
    assert_int_eq(1, change_fd(d, EVM_OP_REMOVE, fd, 0, 0, 0, NULL));
    add_fd(d, fd, FD_EVT_READABLE);
    add_fd(d, fd2, FD_EVT_READABLE);
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
    assert_int_eq(fd2, evt.id);
    wait_for_key(fd2, HID_EVENT_KEY_DOWN);
    wait_for_key(fd2, HID_EVENT_KEY_UP);
    assert_ok(fd_close(fd2));
    expect_nothing(d);
    puts("Press 'a' again");
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
    assert_int_eq(fd, evt.id);

    delay_ms(500);
    assert_ok(fd_close(fd));
    assert_ok(fd_close(d));
}


////////////////////////////////////////////////////////////////////////////////
// evm_level_test

static volatile atomic_int  gLevelCount;

static void level_waiter(void* _Nullable arg)
{
    evm_event_t evt;

    assert_int_eq(1, evm_wait(gMonitor, &evt, 1, 0, NULL, 0, NULL));
    atomic_int_fetch_add(&gLevelCount, 1);
}

// Sources without one-shot mode
void evm_level_test(int argc, char *argv[])
{
    evm_event_t evt[4];
    int fds[2], fds2[2];
    int prevId = -1;

    const int d = make_monitor();
    assert_ok(pipe_create(fds));
    assert_ok(pipe_create(fds2));

    // Unknown flag
    assert_int_eq(-1, add_fd_flags(d, fds[0], FD_EVT_READABLE, 0x8000));
    assert_int_eq(EINVAL, errno);


    // Reported until all data was read. But only once per call
    assert_int_eq(1, add_fd_flags(d, fds[0], FD_EVT_READABLE, 0));
    expect_nothing(d);
    put(fds[1], 3);
    expect_event(d, fds[0], FD_EVT_READABLE, 3, 0);
    expect_event(d, fds[0], FD_EVT_READABLE, 3, 0);
    assert_ssize_eq(2, fd_read(fds[0], gBuf, 2));
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);
    assert_ssize_eq(1, fd_read(fds[0], gBuf, 1));
    expect_nothing(d);
    put(fds[1], 1);
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);

    // Enabling it is allowed but has no effect
    enable_fd(d, fds[0]);
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);


    // Two sources are both reported by a single call and they take turns otherwise
    assert_int_eq(1, add_fd_flags(d, fds2[0], FD_EVT_READABLE, 0));
    put(fds2[1], 1);
    for (int i = 0; i < 3; i++) {
        assert_int_eq(2, evm_wait(d, evt, 4, 0, NULL, 0, &NANOTIME_ZERO));
        assert_true(evt[0].id != evt[1].id);
    }
    for (int i = 0; i < 6; i++) {
        assert_int_eq(1, evm_wait(d, evt, 1, 0, NULL, 0, &NANOTIME_ZERO));
        assert_true(evt[0].id != prevId);
        prevId = evt[0].id;
    }


    // One of them is one-shot
    remove_fd(d, fds2[0]);
    add_fd(d, fds2[0], FD_EVT_READABLE);
    assert_int_eq(2, evm_wait(d, evt, 4, 0, NULL, 0, &NANOTIME_ZERO));
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);
    enable_fd(d, fds2[0]);
    assert_int_eq(2, evm_wait(d, evt, 4, 0, NULL, 0, &NANOTIME_ZERO));


    // Remove and close while they are ready
    remove_fd(d, fds[0]);
    expect_nothing(d);
    assert_int_eq(1, add_fd_flags(d, fds[0], FD_EVT_READABLE, 0));
    expect_event(d, fds[0], FD_EVT_READABLE, 1, 0);
    assert_ok(fd_close(fds[0]));
    expect_nothing(d);
    assert_ok(fd_close(fds[1]));


    // A hangup doesn't go away
    remove_fd(d, fds2[0]);
    assert_int_eq(1, add_fd_flags(d, fds2[0], FD_EVT_READABLE, 0));
    assert_ssize_eq(1, fd_read(fds2[0], gBuf, 1));
    assert_ok(fd_close(fds2[1]));
    for (int i = 0; i < 3; i++) {
        assert_int_eq(1, evm_wait(d, evt, 4, 0, NULL, 0, &NANOTIME_ZERO));
        assert_true((evt[0].events & FD_EVT_HANGUP) != 0);
    }
    assert_ok(fd_close(fds2[0]));
    expect_nothing(d);
    assert_ok(fd_close(d));


    // Two vcpus wait and nobody reads the data. Both are told about it. Only one of
    // them if the source is one-shot
    for (int i = 0; i < 2; i++) {
        const bool isOneShot = (i == 1);

        gMonitor = make_monitor();
        atomic_int_store(&gLevelCount, 0);
        assert_ok(pipe_create(fds));
        assert_int_eq(1, add_fd_flags(gMonitor, fds[0], FD_EVT_READABLE, (isOneShot) ? EVM_FLAG_ONESHOT : 0));
        start_vcpu(level_waiter, NULL);
        start_vcpu(level_waiter, NULL);
        delay_ms(200);
        put(fds[1], 1);
        delay_ms(500);
        assert_int_eq((isOneShot) ? 1 : 2, atomic_int_load(&gLevelCount));

        if (isOneShot) {
            enable_fd(gMonitor, fds[0]);
            delay_ms(200);
            assert_int_eq(2, atomic_int_load(&gLevelCount));
        }
        assert_ok(fd_close(fds[0]));
        assert_ok(fd_close(fds[1]));
        assert_ok(fd_close(gMonitor));
    }
}


////////////////////////////////////////////////////////////////////////////////
// evm_pingpong_test

#define PINGPONG_COUNT  2000

// One byte ping-pong with another process
void evm_pingpong_test(int argc, char *argv[])
{
    proc_spawn_actions_t actions;
    evm_event_t evt;
    int ping[2], pong[2];
    char b = 'x';
    pid_t pid;
    long t;

    const int d = make_monitor();
    assert_ok(pipe_create(ping));
    assert_ok(pipe_create(pong));

    assert_ok(proc_spawn_actions_init(&actions));
    assert_ok(proc_spawn_actions_share_stdio(&actions));
    assert_ok(proc_spawn_actions_pass_fd(&actions, ping[0], 5));
    assert_ok(proc_spawn_actions_pass_fd(&actions, pong[1], 6));
    assert_ok(spawn_child("echo", &actions, &pid));
    assert_ok(proc_spawn_actions_destroy(&actions));

    // The child has to be loaded from disk first
    assert_ssize_eq(1, fd_write(ping[1], &b, 1));
    assert_ssize_eq(1, fd_read(pong[0], &b, 1));


    t = now_ms();
    for (int i = 0; i < PINGPONG_COUNT; i++) {
        assert_ssize_eq(1, fd_write(ping[1], &b, 1));
        assert_ssize_eq(1, fd_read(pong[0], &b, 1));
    }
    t = now_ms() - t;
    printf("blocking read: %d round trips in %ldms\n", PINGPONG_COUNT, t);


    add_fd(d, pong[0], FD_EVT_READABLE);
    t = now_ms();
    for (int i = 0; i < PINGPONG_COUNT; i++) {
        assert_ssize_eq(1, fd_write(ping[1], &b, 1));
        assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
        assert_ssize_eq(1, fd_read(pong[0], &b, 1));
        enable_fd(d, pong[0]);
    }
    t = now_ms() - t;
    printf("one-shot:      %d round trips in %ldms\n", PINGPONG_COUNT, t);


    remove_fd(d, pong[0]);
    assert_int_eq(1, add_fd_flags(d, pong[0], FD_EVT_READABLE, 0));
    t = now_ms();
    for (int i = 0; i < PINGPONG_COUNT; i++) {
        assert_ssize_eq(1, fd_write(ping[1], &b, 1));
        assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
        assert_ssize_eq(1, fd_read(pong[0], &b, 1));
    }
    t = now_ms() - t;
    printf("not one-shot:  %d round trips in %ldms\n", PINGPONG_COUNT, t);


    assert_ok(fd_close(ping[1]));
    expect_exit(pid);
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
    check_event(&evt, pong[0], FD_EVT_HANGUP, 0, 0);
    assert_ok(fd_close(pong[0]));
    assert_ok(fd_close(d));
}
