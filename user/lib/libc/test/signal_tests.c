// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/proc_event.h>
#include <serena/process.h>
#include "asserts.h"


static volatile sig_atomic_t gSigCount;
static volatile sig_atomic_t gLastSig;

static void count_handler(int sig)
{
    gSigCount++;
    gLastSig = sig;
}

// Waits up to about 1 second for the signal vcpu to run a handler
static void wait_for_handler(void)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, 10);
    for (int i = 0; i < 100 && gSigCount == 0; i++) {
        clock_sleep(CLOCK_MONOTONIC, 0, &dly);
    }
}


////////////////////////////////////////////////////////////////////////////////
// signal_test

void signal_test(int argc, char *argv[])
{
    static const int sigs[] = {SIGABRT, SIGFPE, SIGILL, SIGINT, SIGSEGV, SIGTERM};

    // Invalid arguments
    errno = 0;
    assert_true(signal(0, SIG_IGN) == SIG_ERR);
    assert_int_eq(EINVAL, errno);
    assert_true(signal(SIGINT, SIG_ERR) == SIG_ERR);
    assert_true(raise(0) != 0);

    // raise() invokes the handler synchronously; signal() returns the previous
    // handler; SIG_IGN ignores raise()
    for (int i = 0; i < (int)(sizeof(sigs) / sizeof(int)); i++) {
        const int sig = sigs[i];

        gSigCount = 0;
        assert_true(signal(sig, count_handler) == SIG_DFL);
        assert_int_eq(0, raise(sig));
        assert_int_eq(1, gSigCount);
        assert_int_eq(sig, gLastSig);

        assert_true(signal(sig, SIG_IGN) == count_handler);
        assert_int_eq(0, raise(sig));
        assert_int_eq(1, gSigCount);

        assert_true(signal(sig, SIG_DFL) == SIG_IGN);
    }


    // PROC_EVT_INTERRUPT and PROC_EVT_QUIT sent to the process are delivered to the
    // SIGINT and SIGTERM handlers
    gSigCount = 0;
    signal(SIGINT, count_handler);
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, PROC_EVT_INTERRUPT));
    wait_for_handler();
    assert_int_eq(1, gSigCount);
    assert_int_eq(SIGINT, gLastSig);

    // The handler is called again for the next event
    gSigCount = 0;
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, PROC_EVT_INTERRUPT));
    wait_for_handler();
    assert_int_eq(1, gSigCount);

    // Register again after a reset
    gSigCount = 0;
    signal(SIGINT, SIG_DFL);
    signal(SIGINT, count_handler);
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, PROC_EVT_INTERRUPT));
    wait_for_handler();
    assert_int_eq(1, gSigCount);

    gSigCount = 0;
    signal(SIGTERM, count_handler);
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, PROC_EVT_QUIT));
    wait_for_handler();
    assert_int_eq(1, gSigCount);
    assert_int_eq(SIGTERM, gLastSig);


    // SIG_IGN: the process survives a PROC_EVT_INTERRUPT
    gSigCount = 0;
    signal(SIGINT, SIG_IGN);
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, PROC_EVT_INTERRUPT));
    wait_for_handler();
    assert_int_eq(0, gSigCount);

    signal(SIGINT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    puts("ok");
}


////////////////////////////////////////////////////////////////////////////////
// signal_abort_test

static void abort_handler(int sig)
{
    printf("SIGABRT handler: %d\n", sig);
    _Exit(EXIT_SUCCESS);
}

void signal_abort_test(int argc, char *argv[])
{
    signal(SIGABRT, abort_handler);
    abort();
    // -> process should have exited with (regular) status 0
    // -> should not print
    puts("abort() returned");
}


////////////////////////////////////////////////////////////////////////////////
// signal_excpt_test

int sig_movesr(void) = "\tmove.w\tsr, d0\n";

static void ill_handler(int sig)
{
    printf("SIGILL handler: %d\n", sig);
    _Exit(EXIT_SUCCESS);
}

void signal_excpt_test(int argc, char *argv[])
{
    signal(SIGILL, ill_handler);

    const int r = sig_movesr();
    // -> process should have exited with (regular) status 0
    // -> should not print
    printf("sr: %d\n", r);
}
