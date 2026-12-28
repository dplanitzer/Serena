// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/sigset.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"


static void start_vcpu(vcpu_func_t _Nonnull func, void* _Nullable arg)
{
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    assert_not_null(vcpu_acquire(func, arg, &attr));
    vcpu_attr_destroy(&attr);
}

static long now_ms(void)
{
    nanotime_t now;

    clock_time(CLOCK_MONOTONIC, &now);
    return (long)nanotime_ms(&now);
}

// Expects that vcpu 'id' goes away
static void expect_gone(vcpuid_t id)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, 20);
    for (int i = 0; i < 100; i++) {
        errno = 0;
        if (sig_send(SIG_TARGET_VCPU, id, 5) != 0) {
            assert_int_eq(ENOVCPU, errno);
            return;
        }
        clock_sleep(CLOCK_MONOTONIC, 0, &dly);
    }
    assert_true(false);
}


////////////////////////////////////////////////////////////////////////////////
// sig_send_test

static void expect_send_error(int target, id_t id, int signo, int err)
{
    errno = 0;
    assert_int_eq(-1, sig_send(target, id, signo));
    assert_int_eq(err, errno);
}

void sig_send_test(int argc, char *argv[])
{
    const vcpuid_t me = vcpu_id(vcpu_self());
    sigset_t set, sigs;

    // Every signal from 0 to 23 works. By id and with VCPUID_SELF
    for (int i = SIG_MIN; i <= SIG_MAX; i++) {
        assert_ok(sig_send(SIG_TARGET_VCPU, me, i));
        assert_ok(sig_wait(sig_bit(i), 0, NULL, &sigs));
        assert_ulong_eq(sig_bit(i), sigs);

        assert_ok(sig_send(SIG_TARGET_VCPU, VCPUID_SELF, i));
        assert_ok(sig_wait(sig_bit(i), 0, NULL, &sigs));
        assert_ulong_eq(sig_bit(i), sigs);
    }

    // My own group
    assert_ok(sig_send(SIG_TARGET_VCPU_GROUP, vcpu_groupid(vcpu_self()), 0));
    assert_ok(sig_wait(sig_bit(0), 0, NULL, &sigs));
    assert_ulong_eq(sig_bit(0), sigs);


    // A full set does not contain the signals that are reserved for the kernel
    sigset_fill(&set);
    assert_ulong_eq(0x00fffffful, set);
    assert_ok(sig_send(SIG_TARGET_VCPU, me, SIG_MAX));
    assert_ok(sig_wait(set, 0, NULL, &sigs));
    assert_ulong_eq(sig_bit(SIG_MAX), sigs);


    // Signals that are reserved for the kernel and numbers that don't exist
    for (int i = SIG_MAX + 1; i <= SIGSET_SIZE; i++) {
        expect_send_error(SIG_TARGET_VCPU, me, i, EINVAL);
        expect_send_error(SIG_TARGET_VCPU_GROUP, vcpu_groupid(vcpu_self()), i, EINVAL);
    }
    expect_send_error(SIG_TARGET_VCPU, me, -1, EINVAL);


    // Targets that don't exist
    expect_send_error(SIG_TARGET_VCPU, me + 1000, 0, ENOVCPU);
    expect_send_error(SIG_TARGET_VCPU, me + 8, 0, ENOVCPU);
    expect_send_error(SIG_TARGET_VCPU, -1, 0, ENOVCPU);
    expect_send_error(SIG_TARGET_VCPU_GROUP, new_vcpu_groupid(), 0, ENOVCPU);
    expect_send_error(2, me, 0, EINVAL);
    expect_send_error(-1, me, 0, EINVAL);


    // Nothing is left over
    assert_ok(sig_pending(&sigs));
    assert_ulong_eq(0, sigs);
}


////////////////////////////////////////////////////////////////////////////////
// sig_wait_test

// sig_wait() returns all pending signals in the set at once
void sig_wait_test(int argc, char *argv[])
{
    const sigset_t set = sig_bit(0) | sig_bit(15) | sig_bit(2);
    sigset_t sigs;

    // Nothing is pending
    errno = 0;
    assert_int_eq(-1, sig_wait(set, 0, &NANOTIME_ZERO, &sigs));
    assert_int_eq(ETIMEDOUT, errno);


    assert_ok(sig_send(SIG_TARGET_VCPU, 0, 0));
    assert_ok(sig_send(SIG_TARGET_VCPU, 0, 1));
    assert_ok(sig_send(SIG_TARGET_VCPU, 0, 15));
    assert_ok(sig_wait(set, 0, NULL, &sigs));
    assert_ulong_eq(sig_bit(0) | sig_bit(15), sigs);
    errno = 0;
    assert_int_eq(-1, sig_wait(set, 0, &NANOTIME_ZERO, &sigs));
    assert_int_eq(ETIMEDOUT, errno);


    // The signal that isn't in the set is still pending
    assert_ok(sig_pending(&sigs));
    assert_ulong_eq(sig_bit(1), sigs);
    assert_ok(sig_wait(sig_bit(1), 0, NULL, &sigs));
    assert_ulong_eq(sig_bit(1), sigs);


    // Signals that are reserved for the kernel
    for (int i = SIG_MAX + 1; i < SIGSET_SIZE; i++) {
        errno = 0;
        assert_int_eq(-1, sig_wait(sig_bit(i) | sig_bit(0), 0, &NANOTIME_ZERO, &sigs));
        assert_int_eq(EINVAL, errno);
    }
}


////////////////////////////////////////////////////////////////////////////////
// sig_vcpus_test

#define SIG_READY   0
#define SIG_PING    1
#define SIG_PONG    2
#define SIG_STOP    3

#define VCPU_COUNT  12

static vcpuid_t             gMainId;
static volatile vcpuid_t    gVcpuId[VCPU_COUNT];

static void ping_receiver(void* _Nullable arg)
{
    const int idx = (int)arg;
    sigset_t sigs;

    gVcpuId[idx] = vcpu_id(vcpu_self());
    assert_ok(sig_send(SIG_TARGET_VCPU, gMainId, SIG_READY));

    for (;;) {
        assert_ok(sig_wait(sig_bit(SIG_PING) | sig_bit(SIG_STOP), 0, NULL, &sigs));

        if ((sigs & sig_bit(SIG_STOP)) != 0) {
            break;
        }
        assert_ok(sig_send(SIG_TARGET_VCPU, gMainId, SIG_PONG));
    }
}

static void start_receivers(int count)
{
    sigset_t sigs;

    gMainId = vcpu_id(vcpu_self());
    for (int i = 0; i < count; i++) {
        start_vcpu(ping_receiver, (void*)i);
        assert_ok(sig_wait(sig_bit(SIG_READY), 0, NULL, &sigs));
    }
}

static void stop_receivers(int count)
{
    // Every second one first. So vcpus go away in a different order than they came
    for (int k = 0; k < 2; k++) {
        for (int i = k; i < count; i += 2) {
            assert_ok(sig_send(SIG_TARGET_VCPU, gVcpuId[i], SIG_STOP));
            expect_gone(gVcpuId[i]);
        }
    }
}

// The right vcpu receives the signal while vcpus come and go
void sig_vcpus_test(int argc, char *argv[])
{
    nanotime_t dur;
    sigset_t sigs;

    nanotime_from_sec(&dur, 5);
    for (int r = 0; r < 3; r++) {
        start_receivers(VCPU_COUNT);

        for (int i = VCPU_COUNT - 1; i >= 0; i--) {
            assert_ok(sig_send(SIG_TARGET_VCPU, gVcpuId[i], SIG_PING));
            assert_ok(sig_wait(sig_bit(SIG_PONG), 0, &dur, &sigs));
        }

        stop_receivers(VCPU_COUNT);
    }
}


////////////////////////////////////////////////////////////////////////////////
// sig_pingpong_test

#define PINGPONG_COUNT  2000

static void pingpong(int count)
{
    sigset_t sigs;
    long t;

    // The main vcpu talks to the vcpu that was acquired last
    start_receivers(count);
    const vcpuid_t id = gVcpuId[count - 1];

    t = now_ms();
    for (int i = 0; i < PINGPONG_COUNT; i++) {
        assert_ok(sig_send(SIG_TARGET_VCPU, id, SIG_PING));
        assert_ok(sig_wait(sig_bit(SIG_PONG), 0, NULL, &sigs));
    }
    t = now_ms() - t;
    printf("%2d vcpus: %d round trips in %ldms\n", count + 1, PINGPONG_COUNT, t);


    // Nobody waits for this signal. So this is just the cost of sending it
    t = now_ms();
    for (int i = 0; i < PINGPONG_COUNT; i++) {
        assert_ok(sig_send(SIG_TARGET_VCPU, id, 5));
    }
    t = now_ms() - t;
    printf("%2d vcpus: %d signals to a vcpu in %ldms\n", count + 1, PINGPONG_COUNT, t);

    stop_receivers(count);
}

// Signals between two vcpus of the same process
void sig_pingpong_test(int argc, char *argv[])
{
    const vcpuid_t group = vcpu_groupid(vcpu_self());
    sigset_t sigs;
    long t;

    pingpong(1);
    pingpong(VCPU_COUNT);

    // Takes the process lock and walks the list of vcpus
    t = now_ms();
    for (int i = 0; i < PINGPONG_COUNT; i++) {
        assert_ok(sig_send(SIG_TARGET_VCPU_GROUP, group, 5));
    }
    t = now_ms() - t;
    printf(" 1 vcpu:  %d signals to a group in %ldms\n", PINGPONG_COUNT, t);
    assert_ok(sig_wait(sig_bit(5), 0, NULL, &sigs));
}


////////////////////////////////////////////////////////////////////////////////
// sig_urgent_regs_test

#define URGENT_ROUNDS   500

extern int sig_urgent_loop(volatile int* _Nonnull pStop);

static volatile int gUrgentStop;
static volatile int gUrgentIsDone;
static volatile int gUrgentResult;

static void urgent_worker(void* _Nullable arg)
{
    nanotime_t dly;

    gUrgentResult = sig_urgent_loop(&gUrgentStop);
    gUrgentIsDone = 1;

    // The loop returns early if it finds a problem. Stay around until the main vcpu
    // doesn't suspend us anymore
    nanotime_from_ms(&dly, 5);
    while (!gUrgentStop) {
        clock_sleep(CLOCK_MONOTONIC, 0, &dly);
    }
}

// The kernel injects a call to sig_urgent() into a vcpu that is executing user space
// code if someone else wants to suspend it. The interrupted code must not notice this:
// all registers and the condition codes have to stay the same
void sig_urgent_regs_test(int argc, char *argv[])
{
    vcpu_attr_t attr;
    nanotime_t dly;
    vcpu_t vp;
    int rounds = 0;

    gUrgentStop = 0;
    gUrgentIsDone = 0;
    gUrgentResult = 0;

    vcpu_attr_init(&attr);
    vp = vcpu_acquire(urgent_worker, NULL, &attr);
    assert_not_null(vp);
    vcpu_attr_destroy(&attr);

    nanotime_from_ms(&dly, 5);
    while (rounds < URGENT_ROUNDS && !gUrgentIsDone) {
        clock_sleep(CLOCK_MONOTONIC, 0, &dly);
        assert_ok(vcpu_suspend(vp));
        clock_sleep(CLOCK_MONOTONIC, 0, &dly);
        vcpu_resume(vp);
        rounds++;
    }

    gUrgentStop = 1;
    while (!gUrgentIsDone) {
        clock_sleep(CLOCK_MONOTONIC, 0, &dly);
    }

    // 1 -> condition codes have changed; 2 -> a register has changed
    printf("%d rounds, result: %d\n", rounds, gUrgentResult);
    assert_int_eq(0, gUrgentResult);
    assert_int_eq(URGENT_ROUNDS, rounds);
}
