// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <dispatch.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/pipe.h>
#include <serena/proc_event.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>
#include <serena/process.h>
#include <serena/signal.h>
#include "asserts.h"

#define BYTE_COUNT      200
#define SIGNAL_COUNT    200
#define CANCEL_COUNT    500


typedef struct event_item {
    struct dispatch_item    super;
    int                     id;         // descriptor, event or pid
    int                     delay;      // time in ms that the item needs
    bool                    doClose;    // cancel the item and close the descriptor after the first run
    proc_childstate_t       ps;
    volatile bool           isInside;
    volatile int            runCount;
    volatile int            byteCount;
    volatile int            retireCount;
} event_item_t;


static void sleep_ms(int ms)
{
    nanotime_t dur;

    nanotime_from_ms(&dur, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dur);
}

// Waits up to 5 seconds until the counter has reached the expected value
static void wait_for(const volatile int* _Nonnull counter, int value)
{
    for (int i = 0; i < 500 && *counter < value; i++) {
        sleep_ms(10);
    }
    assert_int_eq(value, *counter);
}

static void on_retire(dispatch_item_t _Nonnull item)
{
    ((event_item_t*)item)->retireCount++;
}

static void enter_item(event_item_t* _Nonnull ip)
{
    assert_false(ip->isInside);
    ip->isInside = true;
}

static void leave_item(event_item_t* _Nonnull ip)
{
    if (ip->delay > 0) {
        sleep_ms(ip->delay);
    }
    ip->isInside = false;
    ip->runCount++;
}

static void init_item(event_item_t* _Nonnull ip, dispatch_item_func_t _Nonnull func, int id)
{
    memset(ip, 0, sizeof(event_item_t));
    ip->super.func = func;
    ip->super.retireFunc = on_retire;
    ip->id = id;
}

// Reads a single byte. Removes itself on a hangup
static void on_readable(dispatch_item_t _Nonnull item)
{
    event_item_t* ip = (event_item_t*)item;
    char ch;

    enter_item(ip);
    const ssize_t r = fd_read(ip->id, &ch, 1);
    if (r == 1) {
        ip->byteCount++;
    }
    else if (r == 0) {
        dispatch_cancel_item(dispatch_current_queue(), item);
    }
    if (ip->doClose) {
        dispatch_cancel_item(dispatch_current_queue(), item);
        assert_ok(fd_close(ip->id));
    }
    leave_item(ip);
}

static void on_event(dispatch_item_t _Nonnull item)
{
    event_item_t* ip = (event_item_t*)item;

    enter_item(ip);
    leave_item(ip);
}

static void on_child(dispatch_item_t _Nonnull item)
{
    event_item_t* ip = (event_item_t*)item;

    enter_item(ip);
    assert_ok(proc_waitchild(PROC_STATE_ANY, PROC_CHILD_PID, ip->id, PROC_WAIT_NONBLOCKING, &ip->ps));
    leave_item(ip);
}

static void on_block(void* _Nullable arg)
{
    sleep_ms((int)arg);
}

static int on_nop(void* _Nullable arg)
{
    return 0;
}

static dispatch_t create_dispatcher(size_t minConcurrency, size_t maxConcurrency)
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_ELASTIC_CONCURRENT_UTILITY(1);

    attr.minConcurrency = minConcurrency;
    attr.maxConcurrency = maxConcurrency;

    dispatch_t dq = dispatch_create(&attr);
    assert_not_null(dq);
    return dq;
}

static void terminate_and_destroy(dispatch_t _Nonnull dq)
{
    dispatch_terminate(dq, DISPATCH_TERMINATE_AWAIT_ALL);
    assert_ok(dispatch_destroy(dq));
}

static void create_pipe(int fds[2])
{
    assert_ok(pipe_create(fds));
    fd_setflags(fds[0], FD_FOP_ADD, O_NONBLOCK);
}

static void write_byte(int fd)
{
    assert_ssize_eq(1, fd_write(fd, "x", 1));
}

static void send_event(int event)
{
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, event));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: fd_test

static void check_fd(size_t minConcurrency, size_t maxConcurrency)
{
    dispatch_t dq = create_dispatcher(minConcurrency, maxConcurrency);
    event_item_t item, item2;
    int fds[2], fds2[2];

    // The item runs once per byte although we write more than one at a time
    create_pipe(fds);
    init_item(&item, on_readable, fds[0]);
    assert_ok(dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &item.super));
    for (int i = 0; i < BYTE_COUNT / 4; i++) {
        assert_ssize_eq(4, fd_write(fds[1], "abcd", 4));
    }
    wait_for(&item.byteCount, BYTE_COUNT);

    // It cancels itself on a hangup
    assert_int_eq(0, item.retireCount);
    assert_ok(fd_close(fds[1]));
    wait_for(&item.retireCount, 1);
    assert_int_eq(DISPATCH_STATE_CANCELLED, item.super.state);
    assert_ok(fd_close(fds[0]));


    // An item cancels itself and closes its descriptor
    create_pipe(fds);
    init_item(&item, on_readable, fds[0]);
    item.doClose = true;
    assert_ok(dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &item.super));
    write_byte(fds[1]);
    wait_for(&item.retireCount, 1);
    assert_int_eq(DISPATCH_STATE_CANCELLED, item.super.state);
    assert_int_eq(1, item.runCount);
    assert_ok(fd_close(fds[1]));


    // The number of a closed descriptor is reused. Cancelling the old item must not
    // have an effect on the new one
    create_pipe(fds);
    init_item(&item, on_readable, fds[0]);
    assert_ok(dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &item.super));
    assert_ok(fd_close(fds[0]));
    assert_ok(fd_close(fds[1]));
    create_pipe(fds2);
    assert_int_eq(fds[0], fds2[0]);
    init_item(&item2, on_readable, fds2[0]);
    assert_ok(dispatch_item_on_fd(dq, fds2[0], FD_EVT_READABLE, &item2.super));
    dispatch_cancel_item(dq, &item.super);
    assert_int_eq(1, item.retireCount);
    write_byte(fds2[1]);
    wait_for(&item2.runCount, 1);
    write_byte(fds2[1]);
    wait_for(&item2.runCount, 2);
    assert_int_eq(0, item.runCount);
    dispatch_cancel_item(dq, &item2.super);
    wait_for(&item2.retireCount, 1);
    assert_ok(fd_close(fds2[0]));
    assert_ok(fd_close(fds2[1]));

    terminate_and_destroy(dq);
}

void ev_fd_test(int argc, char *argv[])
{
    puts("serial");
    check_fd(1, 1);
    puts("fixed");
    check_fd(4, 4);
    puts("elastic");
    check_fd(1, 4);
    puts("no permanent worker");
    check_fd(0, 2);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: proc_event_test

static void check_proc_event(size_t minConcurrency, size_t maxConcurrency)
{
    dispatch_t dq = create_dispatcher(minConcurrency, maxConcurrency);
    event_item_t item;

    init_item(&item, on_event, PROC_EVT_INTERRUPT);
    assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_INTERRUPT, &item.super));
    for (int i = 1; i <= 20; i++) {
        send_event(PROC_EVT_INTERRUPT);
        wait_for(&item.runCount, i);
    }

    // An event that arrives while the item is executing runs it again. Never twice at
    // the same time
    item.runCount = 0;
    item.delay = 500;
    send_event(PROC_EVT_INTERRUPT);
    sleep_ms(200);
    send_event(PROC_EVT_INTERRUPT);
    send_event(PROC_EVT_INTERRUPT);
    wait_for(&item.runCount, 2);
    sleep_ms(700);
    assert_int_eq(2, item.runCount);

    dispatch_cancel_item(dq, &item.super);
    assert_int_eq(1, item.retireCount);


    // The item can be used again
    init_item(&item, on_event, PROC_EVT_TTY_SIZE);
    assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_TTY_SIZE, &item.super));
    send_event(PROC_EVT_TTY_SIZE);
    wait_for(&item.runCount, 1);

    // Termination cancels the item
    terminate_and_destroy(dq);
    assert_int_eq(1, item.retireCount);
    send_event(PROC_EVT_TTY_SIZE);
    sleep_ms(100);
    assert_int_eq(1, item.runCount);
}

void ev_proc_test(int argc, char *argv[])
{
    puts("serial");
    check_proc_event(1, 1);
    puts("fixed");
    check_proc_event(4, 4);
    puts("elastic");
    check_proc_event(1, 4);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: child_test

// Runs in the processes that ev_child_test() creates
void ev_child_main_test(int argc, char *argv[])
{
    sleep_ms(500);
    proc_exit(7);
}

static pid_t spawn_child(void)
{
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv2[3];
    static char path[PATH_MAX];

    assert_ok(proc_property(PROC_SELF, PROC_PROP_ABSPATH, path, sizeof(path)));

    argv2[0] = path;
    argv2[1] = "ev_child_main";
    argv2[2] = NULL;

    assert_ok(proc_spawnattr_init(&attr));
    proc_spawnattr_setobserved(&attr, true);
    assert_ok(proc_spawn(NULL, path, argv2, NULL, &attr, NULL, &res));
    assert_ok(proc_spawnattr_destroy(&attr));

    return res.pid;
}

static void check_child(size_t minConcurrency, size_t maxConcurrency)
{
    dispatch_t dq = create_dispatcher(minConcurrency, maxConcurrency);
    event_item_t item[3];

    // The items are retired automatically once the child is gone
    for (int i = 0; i < 3; i++) {
        init_item(&item[i], on_child, spawn_child());
        assert_ok(dispatch_item_on_child(dq, item[i].id, &item[i].super));
    }
    for (int i = 0; i < 3; i++) {
        wait_for(&item[i].retireCount, 1);
        assert_int_eq(1, item[i].runCount);
        assert_int_eq(item[i].id, item[i].ps.pid);
        assert_int_eq(PROC_REASON_EXITED, item[i].ps.reason);
        assert_int_eq(7, item[i].ps.u.status);
    }


    // Suspend, resume, terminate
    init_item(&item[0], on_child, spawn_child());
    assert_ok(dispatch_item_on_child(dq, item[0].id, &item[0].super));
    assert_ok(proc_suspend(item[0].id));
    wait_for(&item[0].runCount, 1);
    assert_int_eq(PROC_STATE_SUSPENDED, item[0].ps.state);
    assert_ok(proc_terminate(item[0].id));
    wait_for(&item[0].retireCount, 1);
    assert_int_eq(PROC_STATE_TERMINATED, item[0].ps.state);
    assert_int_eq(2, item[0].runCount);

    terminate_and_destroy(dq);
}

void ev_child_test(int argc, char *argv[])
{
    puts("serial");
    check_child(1, 1);
    puts("elastic");
    check_child(1, 4);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: func_test

typedef struct func_arg {
    int             id;
    volatile int    runCount;
} func_arg_t;

static void on_func(void* _Nullable arg)
{
    ((func_arg_t*)arg)->runCount++;
}

static void on_slow_func(void* _Nullable arg)
{
    sleep_ms(500);
    ((func_arg_t*)arg)->runCount++;
}

static void on_func_readable(void* _Nullable arg)
{
    func_arg_t* ap = arg;
    char ch;

    if (fd_read(ap->id, &ch, 1) == 1) {
        ap->runCount++;
    }
}

static void on_func_child(void* _Nullable arg)
{
    func_arg_t* ap = arg;
    proc_childstate_t ps;

    assert_ok(proc_waitchild(PROC_STATE_ANY, PROC_CHILD_PID, ap->id, PROC_WAIT_NONBLOCKING, &ps));
    ap->runCount++;
}

static void check_func(size_t minConcurrency, size_t maxConcurrency)
{
    dispatch_t dq = create_dispatcher(minConcurrency, maxConcurrency);
    func_arg_t a = {0, 0}, b = {0, 0};
    int fds[2];

    // Process events. Only the function and the argument matter for a cancel
    assert_ok(dispatch_on_proc(dq, PROC_EVT_TTY_SIZE, on_func, &a));
    assert_ok(dispatch_on_proc(dq, PROC_EVT_INTERRUPT, on_func, &b));
    errno = 0;
    assert_int_eq(-1, dispatch_on_proc(dq, PROC_EVT_INTERRUPT, on_slow_func, &b));
    assert_int_eq(EEXIST, errno);
    errno = 0;
    assert_int_eq(-1, dispatch_on_proc(dq, PROC_EVT_QUIT, NULL, NULL));
    assert_int_eq(EINVAL, errno);
    for (int i = 1; i <= 20; i++) {
        send_event(PROC_EVT_TTY_SIZE);
        wait_for(&a.runCount, i);
    }
    send_event(PROC_EVT_INTERRUPT);
    wait_for(&b.runCount, 1);
    dispatch_cancel(dq, 0, (dispatch_item_func_t)on_func, &a);
    send_event(PROC_EVT_TTY_SIZE);
    send_event(PROC_EVT_INTERRUPT);
    wait_for(&b.runCount, 2);
    sleep_ms(50);
    assert_int_eq(20, a.runCount);
    dispatch_cancel(dq, 0, (dispatch_item_func_t)on_func, DISPATCH_IGNORE_ARG);


    // Cancel while the function is executing
    a.runCount = 0;
    assert_ok(dispatch_on_proc(dq, PROC_EVT_INTERRUPT, on_slow_func, &a));
    send_event(PROC_EVT_INTERRUPT);
    sleep_ms(200);
    dispatch_cancel(dq, 0, (dispatch_item_func_t)on_slow_func, &a);
    wait_for(&a.runCount, 1);
    sleep_ms(50);
    assert_ok(dispatch_on_proc(dq, PROC_EVT_INTERRUPT, on_func, &b));
    b.runCount = 0;
    send_event(PROC_EVT_INTERRUPT);
    wait_for(&b.runCount, 1);
    assert_int_eq(1, a.runCount);


    // Descriptor
    create_pipe(fds);
    a.id = fds[0];
    a.runCount = 0;
    assert_ok(dispatch_on_fd(dq, fds[0], FD_EVT_READABLE, on_func_readable, &a));
    for (int i = 0; i < 10; i++) {
        write_byte(fds[1]);
    }
    wait_for(&a.runCount, 10);
    dispatch_cancel(dq, 0, (dispatch_item_func_t)on_func_readable, &a);
    write_byte(fds[1]);
    sleep_ms(100);
    assert_int_eq(10, a.runCount);
    assert_ok(fd_close(fds[0]));
    assert_ok(fd_close(fds[1]));


    // Signal
    const int signo = dispatch_alloc_signal(dq, -1);
    assert_int_ge(0, signo);
    a.runCount = 0;
    assert_ok(dispatch_on_signal(dq, signo, on_func, &a));
    for (int i = 1; i <= 20; i++) {
        assert_ok(dispatch_send_signal(dq, signo));
        wait_for(&a.runCount, i);
        // Wait until the function is waiting for the next signal
        sleep_ms(10);
    }
    dispatch_cancel(dq, 0, (dispatch_item_func_t)on_func, &a);
    sleep_ms(50);
    assert_ok(dispatch_on_signal(dq, signo, on_func, &a));
    assert_ok(dispatch_send_signal(dq, signo));
    wait_for(&a.runCount, 21);


    // Child. The registration goes away together with the child
    a.id = spawn_child();
    a.runCount = 0;
    assert_ok(dispatch_on_child(dq, a.id, on_func_child, &a));
    wait_for(&a.runCount, 1);


    // Some functions are still registered at this point
    terminate_and_destroy(dq);
}

void ev_func_test(int argc, char *argv[])
{
    puts("serial");
    check_func(1, 1);
    puts("fixed");
    check_func(4, 4);
    puts("elastic");
    check_func(1, 4);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: busy_test

// An event must be handled while other workers are blocked, as long as the dispatcher
// is allowed to have one more worker
void ev_busy_test(int argc, char *argv[])
{
    dispatch_concurrency_info_t info;
    dispatch_t dq = create_dispatcher(1, 3);
    event_item_t item;

    init_item(&item, on_event, PROC_EVT_TTY_SIZE);
    assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_TTY_SIZE, &item.super));
    assert_ok(dispatch_async(dq, on_block, (void*)3000));
    assert_ok(dispatch_async(dq, on_block, (void*)3000));
    sleep_ms(300);
    dispatch_concurrency_info(dq, &info);
    assert_size_eq(3, info.current);
    send_event(PROC_EVT_TTY_SIZE);
    sleep_ms(500);
    assert_int_eq(1, item.runCount);

    // Unused workers go away after some time. The last one keeps waiting for events
    sleep_ms(20000);
    dispatch_concurrency_info(dq, &info);
    assert_size_eq(1, info.current);
    send_event(PROC_EVT_TTY_SIZE);
    wait_for(&item.runCount, 2);

    // One worker is blocked for longer than it takes for the other one to give up
    assert_ok(dispatch_async(dq, on_block, (void*)14000));
    sleep_ms(12000);
    send_event(PROC_EVT_TTY_SIZE);
    sleep_ms(500);
    assert_int_eq(3, item.runCount);

    terminate_and_destroy(dq);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: cancel_test

static void check_cancel(size_t minConcurrency, size_t maxConcurrency)
{
    dispatch_t dq = create_dispatcher(minConcurrency, maxConcurrency);
    event_item_t item;
    int fds[2];

    // Executing
    init_item(&item, on_event, PROC_EVT_TTY_SIZE);
    item.delay = 500;
    assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_TTY_SIZE, &item.super));
    send_event(PROC_EVT_TTY_SIZE);
    sleep_ms(200);
    assert_true(item.isInside);
    dispatch_cancel_item(dq, &item.super);
    assert_int_eq(0, item.retireCount);
    send_event(PROC_EVT_TTY_SIZE);
    wait_for(&item.retireCount, 1);
    sleep_ms(100);
    assert_int_eq(1, item.runCount);


    // Cancel while events arrive: waiting, scheduled or already received by a worker.
    // The item must never run after it was retired
    create_pipe(fds);
    write_byte(fds[1]);
    for (int i = 0; i < CANCEL_COUNT; i++) {
        event_item_t* ip = malloc(sizeof(event_item_t));

        assert_not_null(ip);
        init_item(ip, on_event, fds[0]);
        assert_ok(dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &ip->super));
        if ((i & 3) == 0) {
            sleep_ms(1);
        }
        dispatch_cancel_item(dq, &ip->super);
        wait_for(&ip->retireCount, 1);
        assert_int_eq(DISPATCH_STATE_CANCELLED, ip->super.state);

        // Wait until the worker that has called on_retire() no longer needs the item
        (void)dispatch_priority(dq);
        memset(ip, 0, sizeof(event_item_t));
        free(ip);
    }
    assert_ok(fd_close(fds[0]));
    assert_ok(fd_close(fds[1]));

    terminate_and_destroy(dq);
}

void ev_cancel_test(int argc, char *argv[])
{
    dispatch_t dq = create_dispatcher(1, 1);
    event_item_t item;

    // Waiting: the event has arrived but the only worker is busy with a different item
    init_item(&item, on_event, PROC_EVT_TTY_SIZE);
    assert_ok(dispatch_suspend(dq));
    assert_ok(dispatch_async(dq, on_block, (void*)500));
    assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_TTY_SIZE, &item.super));
    send_event(PROC_EVT_TTY_SIZE);
    dispatch_resume(dq);
    dispatch_cancel_item(dq, &item.super);
    assert_int_eq(1, item.retireCount);
    assert_ok(dispatch_sync(dq, on_nop, NULL));
    sleep_ms(100);
    assert_int_eq(0, item.runCount);
    terminate_and_destroy(dq);

    puts("serial");
    check_cancel(1, 1);
    puts("fixed");
    check_cancel(4, 4);
    puts("elastic");
    check_cancel(1, 4);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: suspend_test

void ev_suspend_test(int argc, char *argv[])
{
    dispatch_t dq = create_dispatcher(1, 2);
    event_item_t item, item2;
    int fds[2];

    create_pipe(fds);
    init_item(&item, on_event, PROC_EVT_INTERRUPT);
    init_item(&item2, on_readable, fds[0]);
    assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_INTERRUPT, &item.super));

    // Events are handled after the resume. The registration is in effect meanwhile
    for (int i = 1; i <= 5; i++) {
        assert_ok(dispatch_suspend(dq));
        send_event(PROC_EVT_INTERRUPT);
        if (i == 1) {
            assert_ok(dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &item2.super));
        }
        write_byte(fds[1]);
        sleep_ms(200);
        assert_int_eq(i - 1, item.runCount);
        assert_int_eq(i - 1, item2.runCount);
        dispatch_resume(dq);
        wait_for(&item.runCount, i);
        wait_for(&item2.runCount, i);
    }


    // Terminate a suspended dispatcher
    assert_ok(dispatch_suspend(dq));
    write_byte(fds[1]);
    terminate_and_destroy(dq);
    assert_int_eq(1, item.retireCount);
    assert_int_eq(1, item2.retireCount);


    // Terminate while an item is executing
    dq = create_dispatcher(1, 2);
    init_item(&item, on_event, PROC_EVT_INTERRUPT);
    item.delay = 500;
    assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_INTERRUPT, &item.super));
    send_event(PROC_EVT_INTERRUPT);
    sleep_ms(200);
    dispatch_terminate(dq, DISPATCH_TERMINATE_CANCEL_ALL | DISPATCH_TERMINATE_AWAIT_ALL);
    assert_int_eq(1, item.runCount);
    assert_int_eq(1, item.retireCount);
    assert_ok(dispatch_destroy(dq));

    assert_ok(fd_close(fds[0]));
    assert_ok(fd_close(fds[1]));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: error_test

void ev_error_test(int argc, char *argv[])
{
    dispatch_t dq = create_dispatcher(1, 1);
    event_item_t item, item2;
    int fds[2];

    create_pipe(fds);
    init_item(&item, on_event, 0);
    init_item(&item2, on_event, 0);

    errno = 0;
    assert_int_eq(-1, dispatch_item_on_fd(dq, 1000, FD_EVT_READABLE, &item.super));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, dispatch_item_on_fd(dq, fds[0], FD_EVT_WRITABLE, &item.super));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, dispatch_item_on_proc_event(dq, PROC_EVT_MAX + 1, &item.super));
    assert_int_eq(EINVAL, errno);
    errno = 0;
    assert_int_eq(-1, dispatch_item_on_child(dq, INT_MAX, &item.super));
    assert_int_eq(ECHILD, errno);

    // The item is in use
    assert_ok(dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &item.super));
    errno = 0;
    assert_int_eq(-1, dispatch_item_on_proc_event(dq, PROC_EVT_TTY_SIZE, &item.super));
    assert_int_eq(EBUSY, errno);
    errno = 0;
    assert_int_eq(-1, dispatch_item_async(dq, 0, &item.super));
    assert_int_eq(EBUSY, errno);
    errno = 0;
    assert_int_eq(-1, dispatch_item_after(dq, 0, &NANOTIME_ZERO, &item.super));
    assert_int_eq(EBUSY, errno);

    // The source is in use
    errno = 0;
    assert_int_eq(-1, dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &item2.super));
    assert_int_eq(EEXIST, errno);

    // The first registration still works
    write_byte(fds[1]);
    for (int i = 0; i < 100 && item.runCount == 0; i++) {
        sleep_ms(10);
    }
    assert_true(item.runCount > 0);

    dispatch_terminate(dq, DISPATCH_TERMINATE_AWAIT_ALL);
    assert_int_eq(1, item.retireCount);
    errno = 0;
    assert_int_eq(-1, dispatch_item_on_fd(dq, fds[0], FD_EVT_READABLE, &item2.super));
    assert_int_eq(ETERMINATED, errno);
    assert_ok(dispatch_destroy(dq));
}


////////////////////////////////////////////////////////////////////////////////
// MARK: signal_test

static void check_signal(size_t minConcurrency, size_t maxConcurrency, bool hasMonitor)
{
    dispatch_t dq = create_dispatcher(minConcurrency, maxConcurrency);
    const int signo = dispatch_alloc_signal(dq, -1);
    event_item_t item, item2;

    assert_int_ge(SIG_MIN, signo);
    init_item(&item, on_event, 0);
    init_item(&item2, on_event, 0);
    assert_ok(dispatch_item_on_signal(dq, signo, &item.super));
    if (hasMonitor) {
        assert_ok(dispatch_item_on_proc_event(dq, PROC_EVT_TTY_SIZE, &item2.super));
    }

    for (int i = 1; i <= SIGNAL_COUNT; i++) {
        // The signal is lost if it is received while the item is still executing. So
        // make sure that the item is waiting again
        while (item.super.state != DISPATCH_STATE_IDLE) {
            sleep_ms(1);
        }
        assert_ok(dispatch_send_signal(dq, signo));
        if (hasMonitor) {
            send_event(PROC_EVT_TTY_SIZE);
        }
        wait_for(&item.runCount, i);
        if (hasMonitor) {
            wait_for(&item2.runCount, i);
        }
    }

    terminate_and_destroy(dq);
    assert_int_eq(1, item.retireCount);
    assert_int_eq((hasMonitor) ? 1 : 0, item2.retireCount);
}

void ev_signal_test(int argc, char *argv[])
{
    for (int i = 0; i < 2; i++) {
        printf("serial, monitor: %d\n", i);
        check_signal(1, 1, i != 0);
        printf("fixed, monitor: %d\n", i);
        check_signal(4, 4, i != 0);
        printf("elastic, monitor: %d\n", i);
        check_signal(1, 4, i != 0);
    }
}
