// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <kpi/uid.h>
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/proc_event.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/process.h>
#include <serena/tty.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"

#define CTEST_PATH      "/Users/admin/ctest"
#define WAITER_COUNT    4
#define CHILD_COUNT     20


static void delay_ms(int ms)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dly);
}

static int update(int d, int op, int type, int id)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = op;
    chg.type = type;
    chg.id = id;
    if (op == EVM_OP_ADD) {
        chg.flags = EVM_FLAG_ONESHOT;
        chg.context = (void*)(id + 1000);
    }

    errno = 0;
    return evm_cntl(d, &chg, 1);
}

static void expect_update_error(int d, int op, int type, int id, int err)
{
    assert_int_eq(-1, update(d, op, type, id));
    assert_int_eq(err, errno);
}

// Waits up to 5 seconds for the event
static void expect_event(int d, int type, int id)
{
    evm_event_t evt;
    nanotime_t dur;

    nanotime_from_ms(&dur, 5000);
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, &dur));
    assert_int_eq(type, evt.type);
    assert_int_eq(id, evt.id);
    assert_uint_eq(0, evt.events);
    assert_ptr_eq((void*)(id + 1000), evt.context);
}

static void expect_nothing(int d)
{
    evm_event_t evt;

    errno = 0;
    assert_int_eq(-1, evm_wait(d, &evt, 1, 0, NULL, 0, &NANOTIME_ZERO));
    assert_int_eq(ETIMEDOUT, errno);
}

static int create_monitor(void)
{
    const int d = evm_create(0);

    assert_int_ge(3, d);
    return d;
}

static void send_to_self(int event)
{
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, event));
}


////////////////////////////////////////////////////////////////////////////////
// Child processes

// Tells the parent that we are ready. The parent resumes us
static void sync_with_parent(void)
{
    assert_ok(proc_suspend(PROC_SELF));
}

static void hang(void)
{
    for (;;) {
        delay_ms(10000);
    }
}

// Runs in the processes that the tests below create
void evm_proc_child_test(int argc, char *argv[])
{
    if (argc != 4) {
        puts("This test is executed by the other evm tests");
        exit(1);
    }

    const char* mode = argv[2];
    const int arg = atoi(argv[3]);

    if (!strcmp(mode, "exit")) {
        proc_exit(arg);
    }
    else if (!strcmp(mode, "delay")) {
        // Exits with status 3 after 'arg' milliseconds
        delay_ms(arg);
        proc_exit(3);
    }
    else if (!strcmp(mode, "hang")) {
        hang();
    }
    else if (!strcmp(mode, "receive")) {
        // Exits with status 100 + event once it has received the event 'arg'
        const int d = create_monitor();

        assert_int_eq(1, update(d, EVM_OP_ADD, EVM_SRC_PROC, arg));
        sync_with_parent();
        expect_event(d, EVM_SRC_PROC, arg);
        proc_exit(100 + arg);
    }
    else if (!strcmp(mode, "unregister")) {
        // The default action is back once all registrations are gone
        const int d1 = create_monitor();
        const int d2 = create_monitor();

        assert_int_eq(1, update(d1, EVM_OP_ADD, EVM_SRC_PROC, arg));
        assert_int_eq(1, update(d2, EVM_OP_ADD, EVM_SRC_PROC, arg));
        assert_int_eq(1, update(d1, EVM_OP_REMOVE, EVM_SRC_PROC, arg));
        assert_ok(fd_close(d2));
        sync_with_parent();
        hang();
    }
    else if (!strcmp(mode, "parent")) {
        // Sends the event 'arg' to the parent
        assert_ok(proc_sendevent(PROC_TARGET_PARENT, 0, arg));
        proc_exit(0);
    }
    assert_true(false);
}

// Starts evm_proc_child_test() in a new process. 'pgrp' is the process group that the
// child should join. -1 means that the child is the leader of a new group
static pid_t spawn_child_in_group(const char* _Nonnull mode, int arg, bool observed, pid_t pgrp)
{
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv2[5];
    char buf[12];

    sprintf(buf, "%d", arg);
    argv2[0] = "ctest";
    argv2[1] = "evm_proc_child";
    argv2[2] = mode;
    argv2[3] = buf;
    argv2[4] = NULL;

    assert_ok(proc_spawnattr_init(&attr));
    proc_spawnattr_setobserved(&attr, observed);
    if (pgrp == -1) {
        assert_ok(proc_spawnattr_settype(&attr, SPAWN_GROUP_LEADER));
    }
    else {
        assert_ok(proc_spawnattr_setpgrp(&attr, pgrp));
    }
    assert_ok(proc_spawn(NULL, CTEST_PATH, argv2, NULL, &attr, NULL, &res));
    assert_ok(proc_spawnattr_destroy(&attr));

    return res.pid;
}

static pid_t spawn_child(const char* _Nonnull mode, int arg)
{
    return spawn_child_in_group(mode, arg, true, -1);
}

static void expect_state(pid_t pid, int flags, int state, int reason, int arg)
{
    const int wstate = (state == PROC_STATE_TERMINATED) ? WAIT_FOR_TERMINATED : (state == PROC_STATE_STOPPED) ? WAIT_FOR_SUSPENDED : WAIT_FOR_RESUMED;
    proc_waitres_t ps;

    assert_ok(proc_wait(wstate, WAIT_PID, pid, flags, &ps));
    assert_int_eq(pid, ps.pid);
    assert_int_eq(state, ps.state);
    assert_int_eq(reason, ps.reason);
    if (reason == WAIT_REASON_EVENT) {
        assert_int_eq(arg, ps.u.event);
    }
    else if (reason == WAIT_REASON_EXITED) {
        assert_int_eq(arg, ps.u.status);
    }
}

static void expect_no_state(pid_t pid, int err)
{
    proc_waitres_t ps;

    errno = 0;
    assert_int_eq(-1, proc_wait(WAIT_FOR_ANY, WAIT_PID, pid, WAIT_NONBLOCKING, &ps));
    assert_int_eq(err, errno);
}

static void terminate_child(pid_t pid)
{
    assert_ok(proc_terminate(pid));
    expect_state(pid, 0, PROC_STATE_TERMINATED, WAIT_REASON_FORCED, 0);
}


////////////////////////////////////////////////////////////////////////////////
// evm_proc_event_test

// Process events that are received by the process itself
void evm_proc_event_test(int argc, char *argv[])
{
    evm_event_t evt[PROC_EVT_MAX + 1];
    evm_change_t chg;
    const int d1 = create_monitor();
    const int d2 = create_monitor();

    // Invalid registrations
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_MIN - 1, EINVAL);
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_MAX + 1, EINVAL);
    expect_update_error(d1, EVM_OP_ENABLE, EVM_SRC_PROC, PROC_EVT_QUIT, ENOENT);
    expect_update_error(d1, EVM_OP_REMOVE, EVM_SRC_PROC, PROC_EVT_QUIT, ENOENT);
    memset(&chg, 0, sizeof(chg));
    chg.op = EVM_OP_ADD;
    chg.type = EVM_SRC_PROC;
    chg.id = PROC_EVT_QUIT;
    chg.events = FD_EVT_READABLE;
    errno = 0;
    assert_int_eq(-1, evm_cntl(d1, &chg, 1));
    assert_int_eq(EINVAL, errno);


    // An event that was sent before the registration isn't delivered
    send_to_self(PROC_EVT_WIN_CHANGE);
    for (int i = PROC_EVT_MIN; i <= PROC_EVT_MAX; i++) {
        assert_int_eq(1, update(d1, EVM_OP_ADD, EVM_SRC_PROC, i));
    }
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_QUIT, EEXIST);
    expect_nothing(d1);


    // Every event replaces its default action
    for (int i = PROC_EVT_MIN; i <= PROC_EVT_MAX; i++) {
        send_to_self(i);
        expect_event(d1, EVM_SRC_PROC, i);
        expect_nothing(d1);
        assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_PROC, i));
        expect_nothing(d1);
    }


    // All at once
    for (int i = PROC_EVT_MIN; i <= PROC_EVT_MAX; i++) {
        send_to_self(i);
    }
    assert_int_eq(PROC_EVT_MAX, evm_wait(d1, evt, PROC_EVT_MAX + 1, 0, NULL, 0, NULL));
    for (int i = PROC_EVT_MIN; i <= PROC_EVT_MAX; i++) {
        assert_int_eq(i, evt[i - 1].id);
        assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_PROC, i));
    }
    expect_nothing(d1);


    // An event that is sent more than once before it is picked up is delivered once
    send_to_self(PROC_EVT_INTERRUPT);
    send_to_self(PROC_EVT_INTERRUPT);
    expect_event(d1, EVM_SRC_PROC, PROC_EVT_INTERRUPT);

    // The source is disabled now. The event is remembered
    send_to_self(PROC_EVT_INTERRUPT);
    send_to_self(PROC_EVT_INTERRUPT);
    expect_nothing(d1);
    assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_PROC, PROC_EVT_INTERRUPT));
    expect_event(d1, EVM_SRC_PROC, PROC_EVT_INTERRUPT);
    assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_PROC, PROC_EVT_INTERRUPT));
    expect_nothing(d1);


    // Every monitor receives the event
    assert_int_eq(1, update(d2, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_INTERRUPT));
    send_to_self(PROC_EVT_INTERRUPT);
    expect_event(d1, EVM_SRC_PROC, PROC_EVT_INTERRUPT);
    expect_event(d2, EVM_SRC_PROC, PROC_EVT_INTERRUPT);
    assert_int_eq(1, update(d2, EVM_OP_ENABLE, EVM_SRC_PROC, PROC_EVT_INTERRUPT));
    expect_nothing(d2);

    // One registration is enough to stay alive. No matter whether it is enabled
    assert_ok(fd_close(d1));
    send_to_self(PROC_EVT_INTERRUPT);
    expect_event(d2, EVM_SRC_PROC, PROC_EVT_INTERRUPT);
    send_to_self(PROC_EVT_INTERRUPT);
    delay_ms(100);

    // An event that wasn't picked up doesn't survive the registration
    assert_int_eq(1, update(d2, EVM_OP_REMOVE, EVM_SRC_PROC, PROC_EVT_INTERRUPT));
    assert_int_eq(1, update(d2, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_INTERRUPT));
    expect_nothing(d2);


    // proc_resume() is reported too
    assert_int_eq(1, update(d2, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_CONTINUE));
    assert_ok(proc_resume(PROC_SELF));
    expect_event(d2, EVM_SRC_PROC, PROC_EVT_CONTINUE);
    assert_ok(fd_close(d2));
}


////////////////////////////////////////////////////////////////////////////////
// evm_proc_dflt_test

static bool is_terminating_event(int event)
{
    return event == PROC_EVT_INTERRUPT || event == PROC_EVT_QUIT || event == PROC_EVT_CPU_LIMIT;
}

static bool is_suspending_event(int event)
{
    return event == PROC_EVT_STOP || event == PROC_EVT_BKG_READ || event == PROC_EVT_BKG_WRITE;
}

// Default actions of the process events
void evm_proc_dflt_test(int argc, char *argv[])
{
    pid_t pid;

    for (int i = PROC_EVT_MIN; i <= PROC_EVT_MAX; i++) {
        // Not registered
        pid = spawn_child("hang", 0);
        assert_ok(proc_sendevent(PROC_TARGET_PROCESS, pid, i));

        if (is_terminating_event(i)) {
            expect_state(pid, 0, PROC_STATE_TERMINATED, WAIT_REASON_EVENT, i);
        }
        else {
            if (is_suspending_event(i)) {
                expect_state(pid, 0, PROC_STATE_STOPPED, WAIT_REASON_EVENT, i);
                assert_ok(proc_sendevent(PROC_TARGET_PROCESS, pid, PROC_EVT_CONTINUE));
                expect_state(pid, 0, PROC_STATE_RUNNING, WAIT_REASON_EVENT, PROC_EVT_CONTINUE);
            }
            else {
                delay_ms(100);
                expect_no_state(pid, EAGAIN);
            }
            terminate_child(pid);
        }


        // Registered
        pid = spawn_child("receive", i);
        expect_state(pid, 0, PROC_STATE_STOPPED, WAIT_REASON_FORCED, 0);
        if (i != PROC_EVT_CONTINUE) {
            // The child remembers it until it runs again
            assert_ok(proc_sendevent(PROC_TARGET_PROCESS, pid, i));
        }
        assert_ok(proc_resume(pid));
        expect_state(pid, 0, PROC_STATE_TERMINATED, WAIT_REASON_EXITED, 100 + i);
    }


    // Not registered anymore
    pid = spawn_child("unregister", PROC_EVT_QUIT);
    expect_state(pid, 0, PROC_STATE_STOPPED, WAIT_REASON_FORCED, 0);
    assert_ok(proc_resume(pid));
    expect_state(pid, 0, PROC_STATE_RUNNING, WAIT_REASON_FORCED, 0);
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, pid, PROC_EVT_QUIT));
    expect_state(pid, 0, PROC_STATE_TERMINATED, WAIT_REASON_EVENT, PROC_EVT_QUIT);


    // A stopped process can be terminated by an event
    pid = spawn_child("hang", 0);
    assert_ok(proc_suspend(pid));
    expect_state(pid, 0, PROC_STATE_STOPPED, WAIT_REASON_FORCED, 0);
    assert_ok(proc_sendevent(PROC_TARGET_PROCESS, pid, PROC_EVT_INTERRUPT));
    expect_state(pid, 0, PROC_STATE_TERMINATED, WAIT_REASON_EVENT, PROC_EVT_INTERRUPT);
}


////////////////////////////////////////////////////////////////////////////////
// evm_proc_target_test

void evm_proc_target_test(int argc, char *argv[])
{
    const int d = create_monitor();
    proc_ids_info_t ids;
    tty_bounds_t bounds;
    char path[16];

    // Children
    errno = 0;
    assert_int_eq(-1, proc_sendevent(PROC_TARGET_CHILDREN, PROC_SELF, PROC_EVT_QUIT));
    assert_int_eq(ESRCH, errno);

    pid_t pid1 = spawn_child("hang", 0);
    pid_t pid2 = spawn_child("hang", 0);
    assert_ok(proc_sendevent(PROC_TARGET_CHILDREN, PROC_SELF, PROC_EVT_QUIT));
    expect_state(pid1, 0, PROC_STATE_TERMINATED, WAIT_REASON_EVENT, PROC_EVT_QUIT);
    expect_state(pid2, 0, PROC_STATE_TERMINATED, WAIT_REASON_EVENT, PROC_EVT_QUIT);


    // Process group
    pid1 = spawn_child("hang", 0);
    pid2 = spawn_child_in_group("hang", 0, true, pid1);
    const pid_t pid3 = spawn_child("hang", 0);
    assert_ok(proc_sendevent(PROC_TARGET_GROUP, pid1, PROC_EVT_INTERRUPT));
    expect_state(pid1, 0, PROC_STATE_TERMINATED, WAIT_REASON_EVENT, PROC_EVT_INTERRUPT);
    expect_state(pid2, 0, PROC_STATE_TERMINATED, WAIT_REASON_EVENT, PROC_EVT_INTERRUPT);
    delay_ms(100);
    expect_no_state(pid3, EAGAIN);
    terminate_child(pid3);
    errno = 0;
    assert_int_eq(-1, proc_sendevent(PROC_TARGET_GROUP, pid1, PROC_EVT_INTERRUPT));
    assert_int_eq(ESRCH, errno);


    // Parent
    assert_int_eq(1, update(d, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_STOP));
    pid1 = spawn_child("parent", PROC_EVT_STOP);
    expect_event(d, EVM_SRC_PROC, PROC_EVT_STOP);
    expect_state(pid1, 0, PROC_STATE_TERMINATED, WAIT_REASON_EXITED, 0);


    // Own group and session. Nobody else cares about this event
    assert_int_eq(1, update(d, EVM_OP_ADD, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE));
    assert_ok(proc_sendevent(PROC_TARGET_GROUP, PROC_SELF, PROC_EVT_WIN_CHANGE));
    expect_event(d, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE);
    assert_int_eq(1, update(d, EVM_OP_ENABLE, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE));
    assert_ok(proc_sendevent(PROC_TARGET_SESSION, PROC_SELF, PROC_EVT_WIN_CHANGE));
    expect_event(d, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE);
    assert_int_eq(1, update(d, EVM_OP_ENABLE, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE));


    // The terminal tells its foreground group about a new screen size
    const int ctl = tty_create(path, sizeof(path), TTY_DFLT_PERMS);
    assert_int_ge(0, ctl);
    const int app = fs_open(NULL, path, O_RDWR);
    assert_int_ge(0, app);
    bounds.columns = 70;
    bounds.rows = 20;
    assert_ok(tty_setbounds(ctl, &bounds));
    expect_nothing(d);
    assert_ok(proc_info(PROC_SELF, PROC_INFO_IDS, &ids));
    assert_ok(tty_setforeground(app, ids.pgrp));
    assert_ok(tty_setbounds(ctl, &bounds));
    expect_nothing(d);
    bounds.rows = 21;
    assert_ok(tty_setbounds(ctl, &bounds));
    expect_event(d, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE);
    assert_ok(tty_setforeground(app, 0));
    assert_ok(fd_close(app));
    assert_ok(fd_close(ctl));

    assert_ok(fd_close(d));
}


////////////////////////////////////////////////////////////////////////////////
// evm_proc_perm_test

static void expect_send_error(int target, pid_t id, int event, int err)
{
    errno = 0;
    assert_int_eq(-1, proc_sendevent(target, id, event));
    assert_int_eq(err, errno);
}

static void expect_control_error(pid_t pid, int err)
{
    errno = 0;
    assert_int_eq(-1, proc_resume(pid));
    assert_int_eq(err, errno);
    errno = 0;
    assert_int_eq(-1, proc_suspend(pid));
    assert_int_eq(err, errno);
    errno = 0;
    assert_int_eq(-1, proc_terminate(pid));
    assert_int_eq(err, errno);
}

// Must be executed by a regular user. Note that the machine halts if systemd isn't
// protected
void evm_proc_perm_test(int argc, char *argv[])
{
    proc_user_info_t info;

    assert_ok(proc_info(PROC_SELF, PROC_INFO_USER, &info));
    assert_true(info.uid != UID_ROOT);

    // kerneld and a process that runs as a different user
    expect_send_error(PROC_TARGET_PROCESS, PID_KERNELD, PROC_EVT_WIN_CHANGE, EPERM);
    expect_send_error(PROC_TARGET_GROUP, PID_KERNELD, PROC_EVT_WIN_CHANGE, EPERM);
    expect_send_error(PROC_TARGET_SESSION, PID_KERNELD, PROC_EVT_WIN_CHANGE, EPERM);
    expect_send_error(PROC_TARGET_PROCESS, PID_SYSTEMD, PROC_EVT_WIN_CHANGE, EPERM);
    expect_control_error(PID_KERNELD, EPERM);
    expect_control_error(PID_SYSTEMD, EPERM);

    // Processes that don't exist
    expect_send_error(PROC_TARGET_PROCESS, INT_MAX, PROC_EVT_WIN_CHANGE, ESRCH);
    expect_send_error(PROC_TARGET_CHILDREN, INT_MAX, PROC_EVT_WIN_CHANGE, ESRCH);
    expect_send_error(PROC_TARGET_GROUP, INT_MAX, PROC_EVT_WIN_CHANGE, ESRCH);
    expect_send_error(PROC_TARGET_SESSION, INT_MAX, PROC_EVT_WIN_CHANGE, ESRCH);
    expect_control_error(INT_MAX, ESRCH);

    // Invalid arguments
    expect_send_error(99, PROC_SELF, PROC_EVT_WIN_CHANGE, EINVAL);
    expect_send_error(PROC_TARGET_PROCESS, PROC_SELF, PROC_EVT_MIN - 1, EINVAL);
    expect_send_error(PROC_TARGET_PROCESS, PROC_SELF, PROC_EVT_MAX + 1, EINVAL);
}


////////////////////////////////////////////////////////////////////////////////
// evm_state_test

// State changes of a child process
void evm_state_test(int argc, char *argv[])
{
    const int d1 = create_monitor();
    const int d2 = create_monitor();
    pid_t pid;

    // A process that doesn't exist, that isn't our child and that isn't observed
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_CHILD, INT_MAX, ECHILD);
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_CHILD, PID_SYSTEMD, ECHILD);
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_CHILD, proc_self(), ECHILD);
    pid = spawn_child_in_group("hang", 0, false, -1);
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_CHILD, pid, ECHILD);
    assert_ok(proc_terminate(pid));


    // The child is running
    pid = spawn_child("delay", 500);
    assert_int_eq(1, update(d1, EVM_OP_ADD, EVM_SRC_CHILD, pid));
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_CHILD, pid, EEXIST);
    expect_nothing(d1);
    expect_event(d1, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_TERMINATED, WAIT_REASON_EXITED, 3);

    // The registration goes away with the child
    expect_update_error(d1, EVM_OP_ENABLE, EVM_SRC_CHILD, pid, ENOENT);
    expect_update_error(d1, EVM_OP_REMOVE, EVM_SRC_CHILD, pid, ENOENT);
    expect_update_error(d1, EVM_OP_ADD, EVM_SRC_CHILD, pid, ECHILD);
    expect_nothing(d1);


    // The child has already terminated
    pid = spawn_child("exit", 7);
    delay_ms(1000);
    assert_int_eq(1, update(d1, EVM_OP_ADD, EVM_SRC_CHILD, pid));
    expect_event(d1, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_TERMINATED, WAIT_REASON_EXITED, 7);


    // The child is suspended
    pid = spawn_child("hang", 0);
    assert_ok(proc_suspend(pid));
    assert_int_eq(1, update(d1, EVM_OP_ADD, EVM_SRC_CHILD, pid));
    expect_event(d1, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_STOPPED, WAIT_REASON_FORCED, 0);
    assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_CHILD, pid));
    expect_nothing(d1);

    // Resumed
    assert_ok(proc_resume(pid));
    expect_event(d1, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_RUNNING, WAIT_REASON_FORCED, 0);

    // The source is disabled
    assert_ok(proc_suspend(pid));
    expect_nothing(d1);
    assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_CHILD, pid));
    expect_event(d1, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_STOPPED, WAIT_REASON_FORCED, 0);
    assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_CHILD, pid));

    // Someone else was faster
    assert_ok(proc_resume(pid));
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_RUNNING, WAIT_REASON_FORCED, 0);
    expect_nothing(d1);


    // Two monitors receive the event but the state is only available once
    assert_int_eq(1, update(d2, EVM_OP_ADD, EVM_SRC_CHILD, pid));
    assert_ok(proc_suspend(pid));
    expect_event(d1, EVM_SRC_CHILD, pid);
    expect_event(d2, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_STOPPED, WAIT_REASON_FORCED, 0);
    expect_no_state(pid, EAGAIN);
    assert_int_eq(1, update(d1, EVM_OP_ENABLE, EVM_SRC_CHILD, pid));
    assert_int_eq(1, update(d2, EVM_OP_ENABLE, EVM_SRC_CHILD, pid));

    assert_ok(proc_terminate(pid));
    expect_event(d1, EVM_SRC_CHILD, pid);
    expect_event(d2, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_TERMINATED, WAIT_REASON_FORCED, 0);
    expect_no_state(pid, ECHILD);
    expect_update_error(d1, EVM_OP_ENABLE, EVM_SRC_CHILD, pid, ENOENT);
    expect_update_error(d2, EVM_OP_ENABLE, EVM_SRC_CHILD, pid, ENOENT);


    // Closing the monitor and leaving with a registered child are fine
    pid = spawn_child("hang", 0);
    assert_int_eq(1, update(d1, EVM_OP_ADD, EVM_SRC_CHILD, pid));
    assert_int_eq(1, update(d2, EVM_OP_ADD, EVM_SRC_CHILD, pid));
    assert_ok(fd_close(d1));
    assert_ok(proc_suspend(pid));
    expect_event(d2, EVM_SRC_CHILD, pid);
}


////////////////////////////////////////////////////////////////////////////////
// evm_proc_level_test

static void add_level(int d, int type, int id)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = EVM_OP_ADD;
    chg.type = type;
    chg.id = id;
    assert_int_eq(1, evm_cntl(d, &chg, 1));
}

static void expect_one(int d, int type, int id)
{
    evm_event_t evt[4];

    assert_int_eq(1, evm_wait(d, evt, 4, 0, NULL, 0, &NANOTIME_ZERO));
    assert_int_eq(type, evt[0].type);
    assert_int_eq(id, evt[0].id);
}

// Process events and child processes without one-shot mode
void evm_proc_level_test(int argc, char *argv[])
{
    const int d = create_monitor();
    evm_event_t evt;

    // A process event is reported once. No need to enable it again
    add_level(d, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE);
    expect_nothing(d);
    for (int i = 0; i < 3; i++) {
        send_to_self(PROC_EVT_WIN_CHANGE);
        expect_one(d, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE);
        expect_nothing(d);
    }
    send_to_self(PROC_EVT_WIN_CHANGE);
    send_to_self(PROC_EVT_WIN_CHANGE);
    expect_one(d, EVM_SRC_PROC, PROC_EVT_WIN_CHANGE);
    expect_nothing(d);


    // A child is reported until its state is picked up
    const pid_t pid = spawn_child("exit", 9);
    add_level(d, EVM_SRC_CHILD, pid);
    assert_int_eq(1, evm_wait(d, &evt, 1, 0, NULL, 0, NULL));
    assert_int_eq(pid, evt.id);
    expect_one(d, EVM_SRC_CHILD, pid);
    expect_one(d, EVM_SRC_CHILD, pid);
    expect_state(pid, WAIT_NONBLOCKING, PROC_STATE_TERMINATED, WAIT_REASON_EXITED, 9);
    expect_nothing(d);

    assert_ok(fd_close(d));
}


////////////////////////////////////////////////////////////////////////////////
// evm_state_mt_test

static int          gMonitor;
static volatile int gReapedCount[WAITER_COUNT];
static volatile int gDoneCount[WAITER_COUNT];

static int total(const volatile int* _Nonnull counts)
{
    int sum = 0;

    for (int i = 0; i < WAITER_COUNT; i++) {
        sum += counts[i];
    }
    return sum;
}

static void reaper(void* _Nullable arg)
{
    const int idx = (int)arg;
    evm_event_t evt;

    while (evm_wait(gMonitor, &evt, 1, 0, NULL, 0, NULL) == 1) {
        assert_int_eq(EVM_SRC_CHILD, evt.type);
        expect_state(evt.id, WAIT_NONBLOCKING, PROC_STATE_TERMINATED, WAIT_REASON_EXITED, 9);
        gReapedCount[idx]++;
    }
    assert_int_eq(EBADF, errno);
    gDoneCount[idx] = 1;
}

// Several vcpus reap child processes while we are still creating them
void evm_state_mt_test(int argc, char *argv[])
{
    vcpu_attr_t attr;

    gMonitor = create_monitor();
    vcpu_attr_init(&attr);
    for (int i = 0; i < WAITER_COUNT; i++) {
        assert_not_null(vcpu_acquire(reaper, (void*)i, &attr));
    }
    vcpu_attr_destroy(&attr);

    for (int i = 0; i < CHILD_COUNT; i++) {
        assert_int_eq(1, update(gMonitor, EVM_OP_ADD, EVM_SRC_CHILD, spawn_child("exit", 9)));
    }

    for (int i = 0; i < 200 && total(gReapedCount) < CHILD_COUNT; i++) {
        delay_ms(50);
    }
    assert_int_eq(CHILD_COUNT, total(gReapedCount));

    assert_ok(fd_close(gMonitor));
    for (int i = 0; i < 100 && total(gDoneCount) < WAITER_COUNT; i++) {
        delay_ms(50);
    }
    assert_int_eq(WAITER_COUNT, total(gDoneCount));
}
