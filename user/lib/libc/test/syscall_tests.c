// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <machine/vcpu_state.h>
#include <serena/_syscall.h>
#include <serena/clock.h>
#include <serena/exception.h>
#include <serena/fd.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"


static void sleep_ms(int ms)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dly);
}

static vcpu_t start_vcpu(vcpu_func_t _Nonnull func, void* _Nullable arg)
{
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    vcpu_t vp = vcpu_acquire(func, arg, &attr);
    assert_not_null(vp);
    vcpu_attr_destroy(&attr);

    return vp;
}


void kern_test(int argc, char *argv[])
{
    assert_int_eq(0, _syscall(SC_nullsys));
}


////////////////////////////////////////////////////////////////////////////////
// errno_test

void errno_test(int argc, char *argv[])
{
    nanotime_t now;

    // A failing call returns -1 and sets errno
    errno = 0;
    assert_int_eq(-1, fd_close(-1));
    assert_int_eq(EBADF, errno);

    errno = 0;
    assert_int_eq(-1, sig_send(SIG_TARGET_VCPU, VCPUID_SELF, -1));
    assert_int_eq(EINVAL, errno);

    errno = 0;
    assert_int_eq(-1, _syscall(_SC_COUNT));
    assert_int_eq(ENOSYS, errno);

    // excpt_raise() doesn't go through _syscall()
    errno = 0;
    assert_int_eq(-1, excpt_raise(9999, NULL));
    assert_int_eq(EINVAL, errno);


    // A successful call leaves errno alone. This includes calls that return a value
    // and calls that return nothing
    errno = 1234;
    assert_int_eq(0, _syscall(SC_nullsys));
    assert_ok(clock_time(CLOCK_MONOTONIC, &now));
    assert_int_ge(1, proc_self());
    assert_not_null(vcpu_self());
    vcpu_yield();
    assert_int_eq(0, _syscall(SC_vcpu_yield));
    assert_int_eq(1234, errno);
}


////////////////////////////////////////////////////////////////////////////////
// errno_exec_test

// The new process image has its own errno
void errno_exec_test(int argc, char *argv[])
{
    const char* argv2[3];

    argv2[0] = "ctest";
    argv2[1] = "errno";
    argv2[2] = NULL;

    assert_int_eq(-1, fd_close(-1));
    assert_ok(proc_exec(NULL, argv2[0], argv2, NULL));
}


////////////////////////////////////////////////////////////////////////////////
// errno_vcpu_test

#define ERRNO_ROUNDS    2000

static volatile int gErrnoIsDone;

static void errno_worker(void* _Nullable arg)
{
    int* const mainErrno = (int*)arg;

    // A new vcpu starts out without an error
    assert_int_eq(0, errno);
    assert_true(&errno != mainErrno);

    for (int i = 0; i < ERRNO_ROUNDS; i++) {
        assert_int_eq(-1, fd_close(-1));
        vcpu_yield();
        assert_int_eq(EBADF, errno);
    }
    gErrnoIsDone = 1;
}

// Every vcpu has its own errno
void errno_vcpu_test(int argc, char *argv[])
{
    gErrnoIsDone = 0;
    start_vcpu(errno_worker, &errno);

    do {
        assert_int_eq(-1, sig_send(SIG_TARGET_VCPU, VCPUID_SELF, -1));
        vcpu_yield();
        assert_int_eq(EINVAL, errno);
    } while (!gErrnoIsDone);
}


////////////////////////////////////////////////////////////////////////////////
// syscall_state_test

static volatile int gStateResult;
static volatile int gStateErrno;
static volatile int gStateIsDone;

static void state_worker(void* _Nullable arg)
{
    sigset_t sigs;

    errno = 0;
    gStateResult = sig_wait(sig_bit(3), 0, NULL, &sigs);
    gStateErrno = errno;
    gStateIsDone = 1;

    // Our 'vcpu_t' has to stay valid until the main vcpu is done with it
    assert_ok(sig_wait(sig_bit(4), 0, NULL, &sigs));
}

static void run_state_round(bool changeResult)
{
    vcpu_state_m68k_t regs;

    gStateIsDone = 0;
    vcpu_t vp = start_vcpu(state_worker, NULL);
    sleep_ms(100);

    // The worker is waiting for the signal. It suspends itself at the end of
    // sig_wait() once it has received the signal
    assert_ok(vcpu_suspend(vp));
    assert_ok(sig_send(SIG_TARGET_VCPU, vcpu_id(vp), 3));
    sleep_ms(100);
    assert_int_eq(0, gStateIsDone);

    // The result is already there and we can change it
    assert_ok(vcpu_state(vp, VCPU_STATE_M68K, &regs));
    assert_ulong_eq(0, regs.d[0]);
    if (changeResult) {
        regs.d[0] = (unsigned long)-EPERM;
        regs.d[1] = (unsigned long)vp;
        assert_ok(vcpu_setstate(vp, VCPU_STATE_M68K, &regs));
    }

    vcpu_resume(vp);
    while (!gStateIsDone) {
        sleep_ms(10);
    }
    assert_int_eq((changeResult) ? -1 : 0, gStateResult);
    assert_int_eq((changeResult) ? EPERM : 0, gStateErrno);

    assert_ok(sig_send(SIG_TARGET_VCPU, vcpu_id(vp), 4));
}

// Looks at the result of a system call and changes it while the vcpu is suspended at
// the end of the system call, like a debugger would do it
void syscall_state_test(int argc, char *argv[])
{
    run_state_round(false);
    run_state_round(true);
}
