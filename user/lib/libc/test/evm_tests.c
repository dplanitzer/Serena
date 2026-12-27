// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"

#define CTEST_PATH      "/Users/admin/ctest"
#define WAITER_COUNT    4
#define EVENT_COUNT     10000
#define SINGLE_COUNT    100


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

static void expect_custom_event(const evm_event_t* _Nonnull evt, int id, intptr_t arg0, intptr_t arg1)
{
    assert_int_eq(EVM_SRC_CUSTOM, evt->type);
    assert_int_eq(id, evt->id);
    assert_uint_eq(0, evt->events);
    assert_long_eq(arg0, evt->data[0]);
    assert_long_eq(arg1, evt->data[1]);
    assert_null(evt->context);
}

// Expects that nothing is available right now
static void expect_nothing(int d)
{
    evm_event_t evt;

    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, 1, 0, NULL, 0, &NANOTIME_ZERO));
    assert_int_eq(ETIMEDOUT, errno);
}


////////////////////////////////////////////////////////////////////////////////
// evm_post_test

void evm_post_test(int argc, char *argv[])
{
    evm_event_t evt[8];
    evm_change_t chg;

    const int d = evm_create(4);
    assert_int_ge(3, d);
    assert_int_eq(FD_TYPE_EVENT_MONITOR, fd_type(d));
    expect_nothing(d);


    // A single event
    assert_ok(evm_post(d, 7, 1234, -1));
    assert_int_eq(1, evm_wait(d, evt, 8, 0, NULL, 0, NULL));
    expect_custom_event(&evt[0], 7, 1234, -1);
    expect_nothing(d);


    // Full queue. The order is the order of the posts, even after a wrap around
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 4; j++) {
            assert_ok(evm_post(d, j, i, j * 2));
        }
        errno = 0;
        assert_int_eq(-1, evm_post(d, 99, 0, 0));
        assert_int_eq(EAGAIN, errno);

        assert_int_eq(1, evm_wait(d, evt, 1, 0, NULL, 0, NULL));
        expect_custom_event(&evt[0], 0, i, 0);
        assert_ok(evm_post(d, 4, i, 8));

        assert_int_eq(4, evm_wait(d, evt, 8, 0, NULL, 0, NULL));
        for (int j = 0; j < 4; j++) {
            expect_custom_event(&evt[j], j + 1, i, (j + 1) * 2);
        }
    }
    expect_nothing(d);


    // Registrations
    memset(&chg, 0, sizeof(chg));
    chg.op = EVM_OP_REMOVE;
    chg.type = EVM_SRC_FD;
    assert_int_eq(0, evm_cntl(d, &chg, 0));
    errno = 0;
    assert_int_eq(-1, evm_cntl(d, &chg, 1));
    assert_int_eq(ENOENT, errno);
    chg.op = EVM_OP_ENABLE;
    errno = 0;
    assert_int_eq(-1, evm_cntl(d, &chg, 1));
    assert_int_eq(ENOENT, errno);
    chg.op = EVM_OP_ADD;
    chg.type = EVM_SRC_CUSTOM;
    errno = 0;
    assert_int_eq(-1, evm_cntl(d, &chg, 1));
    assert_int_eq(EINVAL, errno);
    chg.op = 99;
    errno = 0;
    assert_int_eq(-1, evm_cntl(d, &chg, 1));
    assert_int_eq(EINVAL, errno);


    // Wrong descriptors
    assert_ok(fd_close(d));
    errno = 0;
    assert_int_eq(-1, evm_post(d, 0, 0, 0));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, evm_wait(d, evt, 1, 0, NULL, 0, NULL));
    assert_int_eq(EBADF, errno);

    const int fd = fs_open(NULL, "/dev/null", O_RDWR);
    assert_int_ge(0, fd);
    errno = 0;
    assert_int_eq(-1, evm_post(fd, 0, 0, 0));
    assert_int_eq(EINVAL, errno);
    assert_ok(fd_close(fd));


    // Capacity
    errno = 0;
    assert_int_eq(-1, evm_create(EVM_POST_CAPACITY_MAX + 1));
    assert_int_eq(EINVAL, errno);

    const int d0 = evm_create(0);
    assert_int_ge(3, d0);
    errno = 0;
    assert_int_eq(-1, evm_post(d0, 0, 0, 0));
    assert_int_eq(EAGAIN, errno);
    expect_nothing(d0);
    assert_ok(fd_close(d0));
}


////////////////////////////////////////////////////////////////////////////////
// evm_wait_test

#define SIG_A   0
#define SIG_B   1
#define SIG_C   SIG_MAX

static int      gMonitor;
static vcpuid_t gMainId;

static void delayed_post(void* _Nullable arg)
{
    delay_ms(300);
    assert_ok(evm_post(gMonitor, 1, 0, 0));
}

static void delayed_signal(void* _Nullable arg)
{
    delay_ms(300);
    assert_ok(sig_send(SIG_TARGET_VCPU, gMainId, SIG_A));
}

static void expect_invalid(int d, size_t maxEvents, sigset_t sigs, sigset_t* _Nullable outSigs, int flags, const nanotime_t* _Nullable wtp)
{
    evm_event_t evt;

    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, maxEvents, sigs, outSigs, flags, wtp));
    assert_int_eq(EINVAL, errno);
}

void evm_wait_test(int argc, char *argv[])
{
    const sigset_t sigsAB = sig_bit(SIG_A) | sig_bit(SIG_B);
    evm_event_t evt;
    nanotime_t dur, deadline;
    sigset_t sigs;
    long t;

    gMainId = vcpu_id(vcpu_self());
    gMonitor = evm_create(4);
    const int d = gMonitor;
    assert_int_ge(3, d);


    // Wrong arguments
    nanotime_from_ms(&dur, 300);
    expect_invalid(d, 0, 0, NULL, 0, &dur);
    expect_invalid(d, 1, sigsAB, NULL, 0, &dur);
    for (int i = SIG_MAX + 1; i < SIGSET_SIZE; i++) {
        expect_invalid(d, 1, sig_bit(i) | sig_bit(SIG_A), &sigs, 0, &dur);
    }
    expect_invalid(d, 1, 0, NULL, ~0, &dur);


    // Relative timeout
    t = now_ms();
    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, 1, 0, NULL, 0, &dur));
    assert_int_eq(ETIMEDOUT, errno);
    t = now_ms() - t;
    assert_true(t >= 280 && t < 600);


    // Absolute timeout
    t = now_ms();
    clock_time(CLOCK_MONOTONIC, &deadline);
    nanotime_add(&deadline, &deadline, &dur);
    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, 1, 0, NULL, TIMER_ABSTIME, &deadline));
    assert_int_eq(ETIMEDOUT, errno);
    t = now_ms() - t;
    assert_true(t >= 280 && t < 600);


    // The deadline is in the past. An event is still delivered
    assert_ok(evm_post(d, 2, 0, 0));
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, TIMER_ABSTIME, &deadline));
    expect_custom_event(&evt, 2, 0, 0);
    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, 1, 0, NULL, TIMER_ABSTIME, &deadline));
    assert_int_eq(ETIMEDOUT, errno);


    // An event wakes us up
    sigs = ~0;
    start_vcpu(delayed_post, NULL);
    assert_int_eq(1, evm_wait(d, &evt, 1, sigsAB, &sigs, 0, NULL));
    expect_custom_event(&evt, 1, 0, 0);
    assert_ulong_eq(0, sigs);


    // A signal wakes us up
    start_vcpu(delayed_signal, NULL);
    assert_int_eq(0, evm_wait(d, &evt, 1, sigsAB, &sigs, 0, NULL));
    assert_ulong_eq(sig_bit(SIG_A), sigs);


    // Events and all signals in the set at the same time. The other signal stays
    // pending
    assert_ok(sig_send(SIG_TARGET_VCPU, 0, SIG_A));
    assert_ok(sig_send(SIG_TARGET_VCPU, 0, SIG_B));
    assert_ok(sig_send(SIG_TARGET_VCPU, 0, SIG_C));
    assert_ok(evm_post(d, 3, 0, 0));
    assert_int_eq(1, evm_wait(d, &evt, 1, sigsAB, &sigs, 0, NULL));
    expect_custom_event(&evt, 3, 0, 0);
    assert_ulong_eq(sigsAB, sigs);
    assert_ok(sig_pending(&sigs));
    assert_ulong_eq(sig_bit(SIG_C), sigs);


    // A signal that isn't in the set doesn't matter
    expect_nothing(d);
    assert_ok(sig_wait(sig_bit(SIG_C), 0, NULL, &sigs));
    assert_ulong_eq(sig_bit(SIG_C), sigs);
    assert_ok(sig_pending(&sigs));
    assert_ulong_eq(0, sigs);

    assert_ok(fd_close(d));
}


////////////////////////////////////////////////////////////////////////////////
// evm_mt_test

typedef struct waiter {
    volatile int    count;      // Number of received events
    volatile bool   isDone;
} waiter_t;

static waiter_t gWaiters[WAITER_COUNT];
static uint8_t  gSeen[EVENT_COUNT];

static int received_count(void)
{
    int sum = 0;

    for (int i = 0; i < WAITER_COUNT; i++) {
        sum += gWaiters[i].count;
    }
    return sum;
}

static void wait_for_events(int count, int maxMillis)
{
    const long t = now_ms();

    while (received_count() < count && now_ms() - t < maxMillis) {
        delay_ms(10);
    }
    assert_int_eq(count, received_count());
}

static void wait_for_waiters(void)
{
    for (int i = 0; i < WAITER_COUNT; i++) {
        for (int j = 0; j < 100 && !gWaiters[i].isDone; j++) {
            delay_ms(50);
        }
        assert_true(gWaiters[i].isDone);
    }
}

// Receives events until the monitor is closed
static void batch_waiter(void* _Nullable arg)
{
    waiter_t* self = arg;
    evm_event_t evt[3];
    int prevId = -1;

    for (;;) {
        const int n = evm_wait(gMonitor, evt, 3, 0, NULL, 0, NULL);

        if (n < 0) {
            assert_int_eq(EBADF, errno);
            break;
        }
        assert_int_ge(1, n);

        for (int i = 0; i < n; i++) {
            const int id = evt[i].id;

            expect_custom_event(&evt[i], id, id * 3, ~id);
            assert_true(id > prevId && id < EVENT_COUNT);
            assert_int_eq(0, gSeen[id]);
            gSeen[id] = 1;
            prevId = id;
        }
        self->count += n;
    }
    self->isDone = true;
}

// Every event arrives exactly once and closing the monitor wakes up everybody
void evm_mt_test(int argc, char *argv[])
{
    gMonitor = evm_create(32);
    assert_int_ge(3, gMonitor);

    for (int i = 0; i < WAITER_COUNT; i++) {
        start_vcpu(batch_waiter, &gWaiters[i]);
    }

    for (int id = 0; id < EVENT_COUNT; id++) {
        while (evm_post(gMonitor, id, id * 3, ~id) != 0) {
            assert_int_eq(EAGAIN, errno);
            vcpu_yield();
        }
    }
    wait_for_events(EVENT_COUNT, 10000);

    for (int i = 0; i < EVENT_COUNT; i++) {
        assert_int_eq(1, gSeen[i]);
    }


    // All waiters are blocked now
    for (int i = 0; i < WAITER_COUNT; i++) {
        assert_false(gWaiters[i].isDone);
    }
    delay_ms(200);
    assert_ok(fd_close(gMonitor));
    wait_for_waiters();
}


////////////////////////////////////////////////////////////////////////////////
// evm_timeout_test

static volatile bool gStop;

// Waits for a very short time and then ignores the monitor for a while
static void hasty_waiter(void* _Nullable arg)
{
    waiter_t* self = arg;
    evm_event_t evt;
    nanotime_t dur;

    nanotime_from_ms(&dur, 10);
    while (!gStop) {
        const int n = evm_wait(gMonitor, &evt, 1, 0, NULL, 0, &dur);

        if (n == 1) {
            self->count++;
        }
        else {
            assert_int_eq(ETIMEDOUT, errno);
        }
        delay_ms(700);
    }
    self->isDone = true;
}

static void patient_waiter(void* _Nullable arg)
{
    waiter_t* self = arg;
    evm_event_t evt;

    while (evm_wait(gMonitor, &evt, 1, 0, NULL, 0, NULL) == 1) {
        self->count++;
    }
    assert_int_eq(EBADF, errno);
    self->isDone = true;
}

// A waiter that times out right when an event arrives must not swallow the wakeup.
// The event would otherwise stay in the monitor until a hasty waiter returns
void evm_timeout_test(int argc, char *argv[])
{
    gMonitor = evm_create(4);
    assert_int_ge(3, gMonitor);

    for (int i = 0; i < WAITER_COUNT - 1; i++) {
        start_vcpu(hasty_waiter, &gWaiters[i]);
        delay_ms(200);
    }
    start_vcpu(patient_waiter, &gWaiters[WAITER_COUNT - 1]);
    delay_ms(100);

    for (int i = 0; i < SINGLE_COUNT; i++) {
        assert_ok(evm_post(gMonitor, i, 0, 0));
        wait_for_events(i + 1, 300);
    }

    gStop = true;
    delay_ms(1000);
    assert_ok(fd_close(gMonitor));
    wait_for_waiters();
}


////////////////////////////////////////////////////////////////////////////////
// evm_exit_test

static void hanging_waiter(void* _Nullable arg)
{
    evm_event_t evt;

    (void)evm_wait((int)arg, &evt, 1, 0, NULL, 0, NULL);
    puts("evm_wait() has returned");
}

// Runs in the processes that the tests below create
void evm_child_test(int argc, char *argv[])
{
    if (argc != 4) {
        puts("This test is executed by the other evm tests");
        exit(1);
    }

    const char* mode = argv[2];
    const int arg = atoi(argv[3]);

    if (!strcmp(mode, "exec")) {
        // The monitor is gone after an exec
        errno = 0;
        assert_int_eq(-1, fd_type(arg));
        assert_int_eq(EBADF, errno);
        return;
    }

    // Exits after 500ms or waits until it is terminated
    const int d = evm_create(1);

    assert_int_ge(3, d);
    for (int i = 0; i < WAITER_COUNT; i++) {
        start_vcpu(hanging_waiter, (void*)d);
    }
    if (!strcmp(mode, "exit")) {
        delay_ms(500);
        proc_exit(5);
    }
    hanging_waiter((void*)d);
}

static int spawn_child(const char* _Nonnull mode, const proc_spawn_actions_t* _Nullable actions, pid_t* _Nonnull pid)
{
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv2[5];

    argv2[0] = "ctest";
    argv2[1] = "evm_child";
    argv2[2] = mode;
    argv2[3] = "0";
    argv2[4] = NULL;

    assert_ok(proc_spawnattr_init(&attr));
    proc_spawnattr_setobserved(&attr, true);
    const int r = proc_spawn(NULL, CTEST_PATH, argv2, NULL, &attr, actions, &res);
    const int err = errno;
    assert_ok(proc_spawnattr_destroy(&attr));

    *pid = (r == 0) ? res.pid : 0;
    errno = err;
    return r;
}

// A process can go away while its vcpus are waiting on a monitor
void evm_exit_test(int argc, char *argv[])
{
    proc_childstate_t ps;
    pid_t pid;

    assert_ok(spawn_child("exit", NULL, &pid));
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_EXITED, ps.reason);
    assert_int_eq(5, ps.u.status);

    assert_ok(spawn_child("hang", NULL, &pid));
    delay_ms(1500);
    assert_ok(proc_terminate(pid));
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_FORCED, ps.reason);
}


////////////////////////////////////////////////////////////////////////////////
// evm_private_test

// The descriptor of a monitor can't leave the process. Replaces this process. The
// new image prints the final "ok"
void evm_private_test(int argc, char *argv[])
{
    proc_spawn_actions_t actions;
    const char* argv2[5];
    evm_event_t evt;
    char buf[12];
    pid_t pid;

    const int d = evm_create(4);
    assert_int_ge(3, d);

    errno = 0;
    assert_int_eq(-1, fd_dup(d, 0));
    assert_int_eq(EPERM, errno);
    errno = 0;
    assert_int_eq(-1, fd_dup_to(d, 20));
    assert_int_eq(EPERM, errno);

    errno = 0;
    assert_int_eq(-1, fd_setflags(d, FD_FOP_ADD, O_PERSISTEXEC));
    assert_int_eq(EPERM, errno);
    errno = 0;
    assert_int_eq(-1, fd_setflags(d, FD_FOP_REPLACE, O_PERSISTEXEC));
    assert_int_eq(EPERM, errno);
    assert_int_eq(0, fd_setflags(d, FD_FOP_REMOVE, O_PERSISTEXEC));

    assert_ok(proc_spawn_actions_init(&actions));
    assert_ok(proc_spawn_actions_share_stdio(&actions));
    assert_ok(proc_spawn_actions_share_fd(&actions, d, 5));
    errno = 0;
    assert_int_eq(-1, spawn_child("exit", &actions, &pid));
    assert_int_eq(EPERM, errno);
    assert_ok(proc_spawn_actions_destroy(&actions));

    // The monitor still works after all of this
    assert_ok(evm_post(d, 1, 2, 3));
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
    expect_custom_event(&evt, 1, 2, 3);


    // Replacing the descriptor closes the monitor
    const int d2 = evm_create(1);
    const int fd = fs_open(NULL, "/dev/null", O_RDWR);
    assert_int_ge(3, d2);
    assert_int_ge(0, fd);
    gMonitor = d2;
    start_vcpu(patient_waiter, &gWaiters[0]);
    delay_ms(200);
    assert_false(gWaiters[0].isDone);
    assert_int_eq(d2, fd_dup_to(fd, d2));
    delay_ms(500);
    assert_true(gWaiters[0].isDone);
    assert_int_eq(FD_TYPE_DEVICE, fd_type(d2));


    sprintf(buf, "%d", d);
    argv2[0] = "ctest";
    argv2[1] = "evm_child";
    argv2[2] = "exec";
    argv2[3] = buf;
    argv2[4] = NULL;
    proc_exec(NULL, CTEST_PATH, argv2, NULL);
    assert_true(false);
}
