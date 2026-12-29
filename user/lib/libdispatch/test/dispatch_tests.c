// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <dispatch.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include "asserts.h"

static dispatch_t gDispatcher;
static int gCounter;

static nanotime_t DELAY_500MS;
static nanotime_t DELAY_1000MS;


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_async_test

static void OnAsync(void* _Nonnull ign)
{
    printf("%d\n", gCounter++);
    //nanotime_t dur;
    // nanotime_from_sec(&dur, 2);
    //clock_sleep(clock_uptime, 0, &dur);
    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnAsync, NULL));
}

void async_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    
    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnAsync, NULL));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_sync_test

static int OnSync(void* _Nonnull ign)
{
    nanotime_t dur;

    nanotime_from_ms(&dur, 500);
    clock_sleep(CLOCK_MONOTONIC, 0, &dur);
    printf("%d (Dispatcher: %p)\n", gCounter++, dispatch_current_queue());
    return 1234;
}

void sync_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    while (true) {
        const int r = dispatch_sync(gDispatcher, (dispatch_sync_func_t)OnSync, NULL);

        assert_int_eq(1234, r);
        puts("--------");
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_after_test

static void OnAfter(void* _Nonnull ign)
{
    printf("%d\n", gCounter++);
    assert_ok(dispatch_after(gDispatcher, 0, &DELAY_500MS, (dispatch_async_func_t)OnAfter, NULL));
}

void after_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    nanotime_from_ms(&DELAY_500MS, 500);
    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnAfter, NULL));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_repeating_test

static nanotime_t DELAY_250MS;

static void OnRepeating(void* _Nonnull ign)
{
    printf("%d\n", gCounter++);
}

void repeating_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    nanotime_from_ms(&DELAY_250MS, 250);
    assert_ok(dispatch_repeating(gDispatcher, 0, &DELAY_250MS, &DELAY_250MS, (dispatch_async_func_t)OnRepeating, NULL));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_terminate_test

static void OnAsync2(intptr_t _Nonnull value)
{
    printf("async: %d\n", (int)value);
}

static void OnRepeating2(intptr_t _Nonnull value)
{
    printf("timer: %d\n", (int)value);
}

// Should print async 1 - 3 and then terminate
void terminate_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    nanotime_from_ms(&DELAY_500MS, 500);
    assert_ok(dispatch_repeating(gDispatcher, 0, &DELAY_500MS, &DELAY_500MS, (dispatch_async_func_t)OnRepeating2, (void*)1));
    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnAsync2, (void*)1));
    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnAsync2, (void*)2));
    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnAsync2, (void*)3));

    printf("Terminating...\n");
    dispatch_terminate(gDispatcher, 0);
    assert_ok(dispatch_await_termination(gDispatcher));
    printf("Terminated.\n");
    assert_ok(dispatch_destroy(gDispatcher));
    printf("Success!\n");
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_signal_test

struct siginfo {
    vcpuid_t    group_id;
    int         signo;
};

static void OnReceivedSignal(intptr_t _Nonnull value)
{
    printf("   Received signal\n");
}

static void OnSendSignal(struct siginfo* _Nonnull si)
{
    static int sig_send_toggle;

    if (sig_send_toggle) {
        printf("Sending signal #%d   [sig_send]\n", si->signo);
        assert_ok(sig_send(SIG_TARGET_VCPU_GROUP, si->group_id, si->signo));
    }
    else {
        printf("Sending signal #%d   [dispatch_send_signal]\n", si->signo);
        assert_ok(dispatch_send_signal(gDispatcher, si->signo));
    }

    sig_send_toggle = !sig_send_toggle;
}

// Should print 'Sending signal' and 'Received signal' once every second
void signal_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    struct siginfo si;
    si.group_id = dispatch_signal_target(gDispatcher);
    si.signo = dispatch_alloc_signal(gDispatcher, -1);
    assert_true(si.signo >= SIG_MIN && si.signo <= SIG_MAX);

    printf("vcpu-group-id: %u, signo: %d\n\n", si.group_id, si.signo);


    dispatch_item_t item = calloc(1, sizeof(struct dispatch_item));
    assert_not_null(item);

    item->func = (dispatch_item_func_t)OnReceivedSignal;
    item->retireFunc = (dispatch_retire_func_t)free;

    assert_ok(dispatch_item_on_signal(gDispatcher, si.signo, item));


    nanotime_from_ms(&DELAY_1000MS, 1000);
    assert_ok(dispatch_repeating(gDispatcher, 0, &NANOTIME_ZERO, &DELAY_1000MS, (dispatch_async_func_t)OnSendSignal, &si));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: Helpers for the self-checking tests

static volatile int gRunCount;
static volatile int gRetireCount;

static void _sleep_ms(int ms)
{
    nanotime_t dur;

    nanotime_from_ms(&dur, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dur);
}

static void OnCount(void* _Nullable ign)
{
    gRunCount++;
}

static int OnSyncNop(void* _Nullable ign)
{
    return 0;
}

static void OnItemNop(dispatch_item_t _Nonnull item)
{
}

static void _terminate_and_destroy(dispatch_t _Nonnull dq)
{
    dispatch_terminate(dq, DISPATCH_TERMINATE_AWAIT_ALL);
    assert_ok(dispatch_destroy(dq));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_suspend_test

static int OnSuspendSelf(void* _Nullable arg)
{
    errno = 0;
    return (dispatch_suspend((dispatch_t)arg) == -1) ? errno : 0;
}

// Suspending an idle dispatcher must return (used to hang). Items queued while
// suspended must not run until the dispatcher is resumed.
void suspend_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    dispatch_t dq = dispatch_create(&attr);
    assert_not_null(dq);

    // Give the worker time to go idle
    _sleep_ms(100);
    assert_ok(dispatch_suspend(dq));

    gRunCount = 0;
    assert_ok(dispatch_async(dq, OnCount, NULL));
    assert_ok(dispatch_async(dq, OnCount, NULL));
    assert_ok(dispatch_async(dq, OnCount, NULL));
    _sleep_ms(500);
    assert_int_eq(0, gRunCount);

    dispatch_resume(dq);
    // Serial queue: all earlier items have run once this returns
    assert_ok(dispatch_sync(dq, OnSyncNop, NULL));
    assert_int_eq(3, gRunCount);

    // Suspending from inside the dispatcher would deadlock
    assert_int_eq(EDEADLK, dispatch_sync(dq, OnSuspendSelf, dq));

    _terminate_and_destroy(dq);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_terminate_repeating_test

// Terminating a dispatcher with an active repeating timer must complete (used
// to hang). A NULL or zero repeat interval must be rejected.
void terminate_repeating_test(int argc, char *argv[])
{
    nanotime_t interval;
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    dispatch_t dq = dispatch_create(&attr);
    assert_not_null(dq);

    errno = 0;
    assert_int_eq(-1, dispatch_repeating(dq, 0, &NANOTIME_ZERO, &NANOTIME_ZERO, OnCount, NULL));
    assert_int_eq(EINVAL, errno);
    errno = 0;
    assert_int_eq(-1, dispatch_repeating(dq, 0, &NANOTIME_ZERO, NULL, OnCount, NULL));
    assert_int_eq(EINVAL, errno);

    nanotime_from_ms(&interval, 10);
    gRunCount = 0;
    assert_ok(dispatch_repeating(dq, 0, &NANOTIME_ZERO, &interval, OnCount, NULL));
    _sleep_ms(200);
    assert_true(gRunCount > 0);

    _terminate_and_destroy(dq);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_cancel_signal_test

static void OnRetireSignalItem(dispatch_item_t _Nonnull item)
{
    gRetireCount++;
    free(item);
}

// Cancelling a signal monitor that waits for its signal must retire it (used
// to do nothing). Arming the same monitor twice must fail.
void cancel_signal_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    dispatch_t dq = dispatch_create(&attr);
    assert_not_null(dq);

    const int signo = dispatch_alloc_signal(dq, -1);
    assert_true(signo >= SIG_MIN && signo <= SIG_MAX);

    // Allocating the same signal again fails with EBUSY
    errno = 0;
    assert_int_eq(-1, dispatch_alloc_signal(dq, signo));
    assert_int_eq(EBUSY, errno);

    // Signal 0 is a regular signal
    dispatch_free_signal(dq, 0);
    assert_int_eq(0, dispatch_alloc_signal(dq, 0));
    errno = 0;
    assert_int_eq(-1, dispatch_alloc_signal(dq, 0));
    assert_int_eq(EBUSY, errno);

    // Signals above SIG_MAX are reserved for the kernel
    errno = 0;
    assert_int_eq(-1, dispatch_alloc_signal(dq, SIG_MAX + 1));
    assert_int_eq(EINVAL, errno);


    dispatch_item_t item = calloc(1, sizeof(struct dispatch_item));
    assert_not_null(item);
    item->func = (dispatch_item_func_t)OnReceivedSignal;
    item->retireFunc = OnRetireSignalItem;

    assert_ok(dispatch_item_on_signal(dq, signo, item));

    errno = 0;
    assert_int_eq(-1, dispatch_item_on_signal(dq, signo, item));
    assert_int_eq(EBUSY, errno);

    gRetireCount = 0;
    dispatch_cancel_item(dq, item);
    assert_int_eq(1, gRetireCount);

    dispatch_free_signal(dq, signo);
    _terminate_and_destroy(dq);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_create_invalid_test

// Invalid attributes must fail with EINVAL (used to report EBUSY and leak the
// dispatcher). A timer on a dispatcher with minConcurrency 0 must still fire.
void create_invalid_test(int argc, char *argv[])
{
    dispatch_attr_t attr;

    attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    attr.maxConcurrency = 0;
    errno = 0;
    assert_null(dispatch_create(&attr));
    assert_int_eq(EINVAL, errno);

    attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    attr.minConcurrency = 2;
    errno = 0;
    assert_null(dispatch_create(&attr));
    assert_int_eq(EINVAL, errno);

    attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    attr.qos = 1000;
    errno = 0;
    assert_null(dispatch_create(&attr));
    assert_int_eq(EINVAL, errno);


    attr = DISPATCH_ATTR_INIT_ELASTIC_CONCURRENT_UTILITY(2);
    attr.minConcurrency = 0;
    dispatch_t dq = dispatch_create(&attr);
    assert_not_null(dq);

    gRunCount = 0;
    assert_ok(dispatch_after(dq, 0, &NANOTIME_ZERO, OnCount, NULL));
    _sleep_ms(500);
    assert_int_eq(1, gRunCount);

    _terminate_and_destroy(dq);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_await_invalid_test

// Awaiting a non-awaitable item must fail with EINVAL. Awaiting an awaitable
// item must work.
void await_invalid_test(int argc, char *argv[])
{
    struct dispatch_item item = DISPATCH_ITEM_INIT(OnItemNop, NULL);
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_SERIAL_INTERACTIVE;
    dispatch_t dq = dispatch_create(&attr);
    assert_not_null(dq);

    assert_ok(dispatch_item_async(dq, 0, &item));
    errno = 0;
    assert_int_eq(-1, dispatch_item_await(dq, &item));
    assert_int_eq(EINVAL, errno);

    // Serial queue: 'item' has finished once this returns
    assert_ok(dispatch_sync(dq, OnSyncNop, NULL));

    assert_ok(dispatch_item_async(dq, DISPATCH_SUBMIT_AWAITABLE, &item));
    assert_ok(dispatch_item_await(dq, &item));
    assert_int_eq(DISPATCH_STATE_FINISHED, item.state);

    _terminate_and_destroy(dq);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: dq_stack_size_test

#define STACK_SIZE  (32 * 1024)

static int OnGetStackSize(void* _Nullable ign)
{
    vcpu_stack_info_t info;

    return (vcpu_info(vcpu_self(), VCPU_INFO_STACK, &info) == 0) ? (int)info.size : -1;
}

// Every worker of a dispatcher gets a stack of the requested size. 0 means default size.
void stack_size_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_ELASTIC_CONCURRENT_UTILITY(2);
    dispatch_t dq = dispatch_create(&attr);
    assert_not_null(dq);

    const int dflt_size = dispatch_sync(dq, OnGetStackSize, NULL);
    assert_true(dflt_size > 0 && dflt_size < STACK_SIZE);
    _terminate_and_destroy(dq);


    attr.stackSize = STACK_SIZE;
    dq = dispatch_create(&attr);
    assert_not_null(dq);

    assert_true(dispatch_sync(dq, OnGetStackSize, NULL) >= STACK_SIZE);
    _terminate_and_destroy(dq);
}
