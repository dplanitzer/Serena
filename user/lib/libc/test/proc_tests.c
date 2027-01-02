// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <ext/atomic.h>
#include <ext/nanotime.h>
#include <kpi/syslimits.h>
#include <serena/_syscall.h>
#include <serena/clock.h>
#include <serena/dir.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/host.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"
#include "test_path.h"


////////////////////////////////////////////////////////////////////////////////
// proc_exit_test

static void spin_loop(const char* _Nonnull str)
{
    puts(str);

    for (;;) {
    }
}

static void just_suspend(const char* _Nonnull str)
{
    puts(str);
    assert_ok(vcpu_suspend(vcpu_self()));
}

static void just_wait(const char* _Nonnull str)
{
    puts(str);
    clock_sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &NANOTIME_INF);
}


#define CONCURRENCY 4
void proc_exit_test(int argc, char *argv[])
{
    static const char* gStr[CONCURRENCY] = {"WAIT", "SPIN"};
    static vcpu_t gId[CONCURRENCY + 1];
    vcpu_attr_t attr;

    for (size_t i = 0; i < CONCURRENCY; i++) {
        size_t r = i%2;
        vcpu_func_t func = (vcpu_func_t)((r) ? spin_loop : just_wait);
        void* arg = gStr[r];

        vcpu_attr_init(&attr);
        vcpu_attr_setqos(&attr, VCPU_QOS_INTERACTIVE, VCPU_PRI_NORMAL + i);
        gId[i] = vcpu_acquire(func, arg, &attr);
        assert_not_null(gId[i]);
    }

    vcpu_attr_init(&attr);
    vcpu_attr_setqos(&attr, VCPU_QOS_INTERACTIVE, VCPU_PRI_NORMAL);
    gId[CONCURRENCY] = vcpu_acquire((vcpu_func_t)just_suspend, "SUSPENDED", &attr);
    assert_not_null(gId[CONCURRENCY]);

    
    puts("Waiting...");
    nanotime_t delay;
    nanotime_from_sec(&delay, 2);
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);

    puts("Exiting");
    exit(0);
}


////////////////////////////////////////////////////////////////////////////////
// proc_exec_test

void proc_exec_test(int argc, char *argv[])
{
    printf("About to exec...\n");

    const char* argv2[3];

    argv2[0] = gTestPath;
    argv2[1] = "list";
    argv2[2] = NULL;

    assert_ok(proc_exec(NULL, argv2[0], argv2, NULL));
}


////////////////////////////////////////////////////////////////////////////////
// proc_exec_vcpu_test

static void exec_from_vcpu(void* _Nullable arg)
{
    const char* argv2[3];

    argv2[0] = gTestPath;
    argv2[1] = "vcpu_stack";
    argv2[2] = NULL;

    proc_exec(NULL, argv2[0], argv2, NULL);
    assert_true(false);
}

// A vcpu other than the main vcpu replaces the process image. It becomes the
// new main vcpu and gets a new stack. The new image prints the final "ok"
void proc_exec_vcpu_test(int argc, char *argv[])
{
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    vcpu_attr_setstacksize(&attr, 16384);
    assert_not_null(vcpu_acquire(exec_from_vcpu, NULL, &attr));
}


////////////////////////////////////////////////////////////////////////////////
// proc_wd_test

#define SCRIPT_NAME "ctest_wd_script"

static void require_args(int expected, int argc)
{
    if (argc != expected) {
        puts("This test is executed by proc_wd. Run 'ctest proc_wd' instead");
        exit(1);
    }
}

// Runs in the processes that proc_wd_test() creates. argv[2] is the expected
// current working directory
void proc_wd_child_test(int argc, char *argv[])
{
    char cwd[PATH_MAX];

    require_args(3, argc);
    assert_ok(proc_cwd(cwd, sizeof(cwd)));
    printf("cwd: '%s', expected: '%s'\n", cwd, argv[2]);
    assert_int_eq(0, strcmp(cwd, argv[2]));
}

// Runs as the interpreter of the script that proc_wd_test() creates. The
// interpreter has to be able to open the script with the path in argv[2]
void proc_wd_script_test(int argc, char *argv[])
{
    require_args(4, argc);
    printf("script: '%s'\n", argv[2]);
    assert_int_eq(0, strcmp(argv[2], "/tmp/" SCRIPT_NAME));
    assert_int_eq(0, strcmp(argv[3], "arg"));
    assert_int_eq(0, strcmp(argv[0], gTestPath));

    FILE* fp = fopen(argv[2], "r");
    assert_not_null(fp);
    fclose(fp);
}

static void create_script(void)
{
    FILE* fp = fopen("/tmp/" SCRIPT_NAME, "w");

    assert_not_null(fp);
    assert_true(fprintf(fp, "#!%s proc_wd_script\n", gTestPath) > 0);
    assert_ok(fclose(fp));
    assert_ok(fs_setperms(NULL, "/tmp/" SCRIPT_NAME, fs_perms_from_octal(0755)));
}

static void wait_for_child(pid_t pid)
{
    proc_childstate_t ps;

    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_EXITED, ps.reason);
    assert_int_eq(0, ps.u.status);
}

// Opens the directory that contains ctest and returns the filename of ctest in 'name'
static dir_t open_test_dir(const char* _Nonnull * _Nonnull name)
{
    static char dir[PATH_MAX];

    assert_int_eq('/', gTestPath[0]);
    strcpy(dir, gTestPath);
    char* lastSlash = strrchr(dir, '/');
    lastSlash[(lastSlash == dir) ? 1 : 0] = '\0';
    *name = strrchr(gTestPath, '/') + 1;

    dir_t dp = fs_open_directory(NULL, dir);
    assert_not_null(dp);
    return dp;
}

void proc_wd_test(int argc, char *argv[])
{
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    proc_spawnres_t res;
    const char* argv2[4];
    const char* name;

    dir_t wd = open_test_dir(&name);

    argv2[0] = name;
    argv2[1] = "proc_wd_child";
    argv2[2] = "/tmp";
    argv2[3] = NULL;

    // Move to a directory that doesn't contain ctest
    assert_ok(proc_setcwd("/tmp"));
    assert_ok(proc_spawnattr_init(&attr));
    proc_spawnattr_setobserved(&attr, true);


    // Not found without the working directory override
    errno = 0;
    assert_int_eq(-1, proc_spawn(NULL, name, argv2, NULL, &attr, NULL, &res));
    assert_int_eq(ENOENT, errno);
    assert_int_eq(SPAWN_PHASE_EXEC, res.err_phase);

    errno = 0;
    assert_int_eq(-1, proc_exec(NULL, name, argv2, NULL));
    assert_int_eq(ENOENT, errno);


    // Found with it. The child still inherits our current working directory
    assert_ok(proc_spawn(wd, name, argv2, NULL, &attr, NULL, &res));
    wait_for_child(res.pid);


    // A spawn action changes the current working directory of the child but not
    // where the executable is looked up
    argv2[2] = "/System";
    assert_ok(proc_spawn_actions_init(&actions));
    assert_ok(proc_spawn_actions_share_stdio(&actions));
    assert_ok(proc_spawn_actions_setcwd(&actions, "/System"));
    assert_ok(proc_spawn(wd, name, argv2, NULL, &attr, &actions, &res));
    wait_for_child(res.pid);
    assert_ok(proc_spawn_actions_destroy(&actions));


    // The interpreter of a script gets the absolute path of the script
    const char* argv3[3];
    argv3[0] = SCRIPT_NAME;
    argv3[1] = "arg";
    argv3[2] = NULL;

    create_script();
    dir_t tmpDir = fs_open_directory(NULL, "/tmp");
    assert_not_null(tmpDir);
    assert_ok(proc_setcwd("/System"));
    assert_ok(proc_spawn(tmpDir, SCRIPT_NAME, argv3, NULL, &attr, NULL, &res));
    wait_for_child(res.pid);
    assert_ok(proc_setcwd("/tmp"));
    assert_ok(dir_close(tmpDir));
    assert_ok(fs_remove(NULL, "/tmp/" SCRIPT_NAME));


    // Bad working directories
    const int fd = fs_open(wd, name, O_RDONLY);
    assert_int_ge(0, fd);
    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_spawn, fd, name, argv2, NULL, &attr, NULL, &res));
    assert_int_eq(ENOTDIR, errno);
    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_exec, fd, name, argv2, NULL));
    assert_int_eq(ENOTDIR, errno);
    assert_ok(fd_close(fd));

    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_spawn, fd, name, argv2, NULL, &attr, NULL, &res));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_exec, fd, name, argv2, NULL));
    assert_int_eq(EBADF, errno);

    assert_ok(proc_spawnattr_destroy(&attr));


    // Replaces this process. The new image prints the final "ok"
    argv2[2] = "/tmp";
    proc_exec(wd, name, argv2, NULL);
    assert_true(false);
}


////////////////////////////////////////////////////////////////////////////////
// proc_abspath_test

// Runs in the processes that proc_abspath_test() creates. argv[2] is the expected
// path. argv[0] is a lie
void proc_abspath_child_test(int argc, char *argv[])
{
    char buf[PATH_MAX];

    if (argc != 3) {
        puts("This test is executed by proc_abspath. Run 'ctest proc_abspath' instead");
        exit(1);
    }

    assert_ok(proc_property(PROC_SELF, PROC_PROP_ABSPATH, buf, sizeof(buf)));
    printf("path: '%s', expected: '%s'\n", buf, argv[2]);
    assert_int_eq(0, strcmp(buf, argv[2]));

    assert_ok(proc_property(PROC_SELF, PROC_PROP_NAME, buf, sizeof(buf)));
    assert_int_eq(0, strcmp(buf, strrchr(argv[2], '/') + 1));

    assert_int_eq(0, strcmp(argv[0], "made/up"));
}

// The path and name of a process come from the executable file and not from argv[0]
void proc_abspath_test(int argc, char *argv[])
{
    static char dirPath[PATH_MAX];
    static char expected[PATH_MAX];
    static char relPath[PATH_MAX];
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv2[4];
    const char* name;

    argv2[0] = "made/up";
    argv2[1] = "proc_abspath_child";
    argv2[2] = gTestPath;
    argv2[3] = NULL;

    dir_t wd = open_test_dir(&name);
    assert_ok(proc_spawnattr_init(&attr));
    proc_spawnattr_setobserved(&attr, true);


    // Absolute path
    assert_ok(proc_spawn(NULL, gTestPath, argv2, NULL, &attr, NULL, &res));
    wait_for_child(res.pid);


    // Relative to the current working directory
    strcpy(dirPath, gTestPath);
    dirPath[strlen(dirPath) - strlen(name)] = '\0';
    assert_ok(proc_setcwd(dirPath));
    assert_ok(proc_cwd(dirPath, sizeof(dirPath)));
    if (!strcmp(dirPath, "/")) {
        dirPath[0] = '\0';
    }

    sprintf(relPath, "./%s", name);
    sprintf(expected, "%s/%s", dirPath, relPath);
    argv2[2] = expected;
    assert_ok(proc_spawn(NULL, relPath, argv2, NULL, &attr, NULL, &res));
    wait_for_child(res.pid);


    // Relative to a working directory override
    assert_ok(proc_setcwd("/tmp"));
    sprintf(expected, "%s/%s", dirPath, name);
    assert_ok(proc_spawn(wd, name, argv2, NULL, &attr, NULL, &res));
    wait_for_child(res.pid);
    assert_ok(proc_spawnattr_destroy(&attr));


    // A failed exec doesn't change the path
    assert_int_eq(-1, proc_exec(NULL, "/tmp/does_not_exist", argv2, NULL));
    assert_ok(proc_property(PROC_SELF, PROC_PROP_ABSPATH, relPath, sizeof(relPath)));
    assert_int_eq(0, strcmp(relPath, gTestPath));


    // Replaces this process. The new image prints the final "ok"
    proc_exec(wd, name, argv2, NULL);
    assert_true(false);
}


// A regular user isn't able to change the identity of a process
void proc_setowner_test(int argc, char *argv[])
{
    proc_user_info_t before, after;

    assert_ok(proc_info(PROC_SELF, PROC_INFO_USER, &before));
    assert_true(before.uid != 0);

    errno = 0;
    assert_int_eq(-1, proc_setowner(0, 0));
    assert_int_eq(EPERM, errno);
    errno = 0;
    assert_int_eq(-1, proc_setowner(before.uid, before.gid));
    assert_int_eq(EPERM, errno);
    errno = 0;
    assert_int_eq(-1, proc_setowner((uid_t)-1, 0));
    assert_int_eq(EINVAL, errno);

    assert_ok(proc_info(PROC_SELF, PROC_INFO_USER, &after));
    assert_true(after.uid == before.uid);
    assert_true(after.gid == before.gid);
}


// Only the system systemd is allowed to shut down the machine. Note that the machine
// halts if this test fails
void host_shutdown_test(int argc, char *argv[])
{
    errno = 0;
    assert_int_eq(-1, host_shutdown(0));
    assert_int_eq(EPERM, errno);
}


////////////////////////////////////////////////////////////////////////////////
// Child processes

#define STOP_COUNT      50
#define STRESS_COUNT    100

static void delay_ms(int ms)
{
    nanotime_t dly;

    nanotime_from_ms(&dly, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &dly);
}

// Starts proc_child_test() in a new process. 'arg' is the argument of 'mode'
static pid_t spawn_child(const char* _Nonnull mode, int arg, bool observed)
{
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv2[5];
    char buf[12];

    sprintf(buf, "%d", arg);
    argv2[0] = gTestPath;
    argv2[1] = "proc_child";
    argv2[2] = mode;
    argv2[3] = buf;
    argv2[4] = NULL;

    assert_ok(proc_spawnattr_init(&attr));
    assert_false(proc_spawnattr_observed(&attr));
    proc_spawnattr_setobserved(&attr, observed);
    assert_bool_eq(observed, proc_spawnattr_observed(&attr));
    assert_ok(proc_spawn(NULL, gTestPath, argv2, NULL, &attr, NULL, &res));
    assert_ok(proc_spawnattr_destroy(&attr));

    return res.pid;
}

// Running processes and zombies exist
static bool proc_exists(pid_t pid)
{
    proc_user_info_t info;

    return (proc_info(pid, PROC_INFO_USER, &info) == 0) ? true : false;
}

static void wait_until_gone(pid_t pid)
{
    for (int i = 0; i < 100 && proc_exists(pid); i++) {
        delay_ms(50);
    }
    assert_false(proc_exists(pid));
}

static size_t get_proc_count(void)
{
    host_rescounts_info_t info;

    assert_ok(host_info(HOST_INFO_RESCOUNTS, &info));
    return info.proc_count;
}

static void expect_exit(pid_t pid, int status)
{
    proc_childstate_t ps;

    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(pid, ps.pid);
    assert_int_eq(PROC_STATE_TERMINATED, ps.state);
    assert_int_eq(PROC_REASON_EXITED, ps.reason);
    assert_int_eq(status, ps.u.status);
}

static void expect_wait_error(int match, pid_t id, int flags, int err)
{
    proc_childstate_t ps;

    errno = 0;
    assert_int_eq(-1, proc_waitchild(PROC_STATE_ANY, match, id, flags, &ps));
    assert_int_eq(err, errno);
}


// Runs in the processes that the tests below create
void proc_child_test(int argc, char *argv[])
{
    if (argc != 4) {
        puts("This test is executed by the other proc tests");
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
        just_wait("hanging");
    }
    else if (!strcmp(mode, "stop")) {
        // Stops itself 'arg' times
        for (int i = 0; i < arg; i++) {
            assert_ok(proc_suspend(proc_self()));
        }
        proc_exit(0);
    }
    else if (!strcmp(mode, "parent")) {
        // Leaves all kinds of children behind
        const pid_t zombie = spawn_child("exit", 0, true);
        (void)spawn_child("exit", 0, false);
        (void)spawn_child("hang", 0, true);
        (void)spawn_child("hang", 0, false);
        const pid_t suspended = spawn_child("hang", 0, true);
        proc_childstate_t ps;

        assert_ok(proc_suspend(suspended));
        assert_ok(proc_waitchild(PROC_STATE_SUSPENDED, PROC_CHILD_PID, suspended, 0, &ps));
        delay_ms(500);
        assert_true(proc_exists(zombie));
        proc_exit(0);
    }
    assert_true(false);
}


////////////////////////////////////////////////////////////////////////////////
// proc_observed_test

void proc_observed_test(int argc, char *argv[])
{
    // No children at all
    expect_wait_error(PROC_CHILD_ANY, 0, 0, ECHILD);


    // A child that isn't observed is invisible and goes away on its own
    pid_t pid = spawn_child("delay", 500, false);
    assert_true(proc_exists(pid));
    expect_wait_error(PROC_CHILD_PID, pid, 0, ECHILD);
    expect_wait_error(PROC_CHILD_ANY, 0, 0, ECHILD);
    wait_until_gone(pid);


    // An observed child that terminates before we wait
    pid = spawn_child("exit", 7, true);
    delay_ms(500);
    assert_true(proc_exists(pid));
    expect_exit(pid, 7);
    assert_false(proc_exists(pid));
    expect_wait_error(PROC_CHILD_PID, pid, 0, ECHILD);


    // An observed child that terminates while we wait
    pid = spawn_child("delay", 500, true);
    expect_wait_error(PROC_CHILD_PID, pid, PROC_WAIT_NONBLOCKING, EAGAIN);
    expect_wait_error(PROC_CHILD_GROUP, pid, 0, ECHILD);
    expect_exit(pid, 3);
    assert_false(proc_exists(pid));


    // Both kinds of children at the same time
    const pid_t pid2 = spawn_child("hang", 0, false);
    proc_childstate_t ps;

    pid = spawn_child("delay", 300, true);
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_ANY, 0, 0, &ps));
    assert_int_eq(pid, ps.pid);
    expect_wait_error(PROC_CHILD_ANY, 0, 0, ECHILD);
    assert_ok(proc_terminate(pid2));
    wait_until_gone(pid2);
}


////////////////////////////////////////////////////////////////////////////////
// proc_waitchild_vcpu_test

static volatile int gWaiterCount;

static void child_waiter(void* _Nullable arg)
{
    expect_exit((pid_t)arg, 3);
    gWaiterCount++;
}

// Two vcpus wait for different children. Neither of them is the main vcpu
void proc_waitchild_vcpu_test(int argc, char *argv[])
{
    const pid_t pid1 = spawn_child("delay", 1500, true);
    const pid_t pid2 = spawn_child("delay", 500, true);
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    assert_not_null(vcpu_acquire(child_waiter, (void*)pid1, &attr));
    assert_not_null(vcpu_acquire(child_waiter, (void*)pid2, &attr));

    for (int i = 0; i < 100 && gWaiterCount < 2; i++) {
        delay_ms(50);
    }
    assert_int_eq(2, gWaiterCount);
    expect_wait_error(PROC_CHILD_ANY, 0, 0, ECHILD);
}


////////////////////////////////////////////////////////////////////////////////
// proc_stop_test

void proc_stop_test(int argc, char *argv[])
{
    proc_childstate_t ps;

    // We stop and resume the child
    pid_t pid = spawn_child("hang", 0, true);
    for (int i = 0; i < STOP_COUNT; i++) {
        assert_ok(proc_suspend(pid));
        assert_ok(proc_waitchild(PROC_STATE_SUSPENDED, PROC_CHILD_PID, pid, 0, &ps));
        assert_int_eq(PROC_STATE_SUSPENDED, ps.state);
        assert_ok(proc_resume(pid));
        assert_ok(proc_waitchild(PROC_STATE_RUNNING, PROC_CHILD_PID, pid, 0, &ps));
        assert_int_eq(PROC_STATE_RUNNING, ps.state);
    }
    assert_ok(proc_terminate(pid));
    assert_ok(proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps));
    assert_int_eq(PROC_REASON_FORCED, ps.reason);


    // The child stops itself and we resume it as fast as we can. It must never get
    // stuck
    pid = spawn_child("stop", STOP_COUNT, true);
    for (int i = 0; i < STOP_COUNT; i++) {
        assert_ok(proc_waitchild(PROC_STATE_SUSPENDED, PROC_CHILD_PID, pid, 0, &ps));
        assert_ok(proc_resume(pid));
    }
    expect_exit(pid, 0);


    // A suspended process can be terminated
    pid = spawn_child("hang", 0, false);
    assert_ok(proc_suspend(pid));
    assert_ok(proc_terminate(pid));
    wait_until_gone(pid);
}


////////////////////////////////////////////////////////////////////////////////
// proc_family_test

// A process that exits takes all of its children with it
void proc_family_test(int argc, char *argv[])
{
    const size_t count = get_proc_count();

    pid_t pid = spawn_child("parent", 0, true);
    expect_exit(pid, 0);
    assert_size_eq(count, get_proc_count());

    pid = spawn_child("parent", 0, false);
    wait_until_gone(pid);
    assert_size_eq(count, get_proc_count());
}


////////////////////////////////////////////////////////////////////////////////
// proc_stress_test

// Runs a small command many times
void proc_stress_test(int argc, char *argv[])
{
    const size_t count = get_proc_count();
    proc_spawn_actions_t actions;
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv2[2];

    argv2[0] = "cpu";
    argv2[1] = NULL;

    const int fd = fs_open(NULL, "/dev/null", O_RDWR);
    assert_int_ge(0, fd);
    assert_ok(proc_spawn_actions_init(&actions));
    for (int i = FD_STDIN; i <= FD_STDERR; i++) {
        assert_ok(proc_spawn_actions_share_fd(&actions, fd, i));
    }
    assert_ok(proc_spawnattr_init(&attr));

    for (int i = 0; i < STRESS_COUNT; i++) {
        const bool observed = (i & 1) ? true : false;

        proc_spawnattr_setobserved(&attr, observed);
        assert_ok(proc_spawn(NULL, "/System/Commands/cpu", argv2, NULL, &attr, &actions, &res));
        if (observed) {
            expect_exit(res.pid, 0);
        }
    }
    wait_until_gone(res.pid);

    // Those that aren't observed may still be busy with terminating
    for (int i = 0; i < 100 && get_proc_count() != count; i++) {
        delay_ms(50);
    }
    assert_size_eq(count, get_proc_count());

    assert_ok(proc_spawnattr_destroy(&attr));
    assert_ok(proc_spawn_actions_destroy(&actions));
    assert_ok(fd_close(fd));
}


////////////////////////////////////////////////////////////////////////////////
// proc_schedparam_test

#define SPINNER_COUNT       3
#define NICE_CHANGE_COUNT   500

static volatile bool        gStopSpinning;
static volatile atomic_int  gSpinnerCount;

static void spinner(void* _Nullable arg)
{
    while (!gStopSpinning) {
    }
    atomic_int_fetch_add(&gSpinnerCount, 1);
}

// Uses the CPU for 'ms' milliseconds without ever blocking
static void burn_cpu(int ms)
{
    nanotime_t now, dur, end;

    nanotime_from_ms(&dur, ms);
    assert_ok(clock_time(CLOCK_MONOTONIC, &now));
    nanotime_add(&end, &now, &dur);
    do {
        assert_ok(clock_time(CLOCK_MONOTONIC, &now));
    } while (nanotime_lt(&now, &end));
}

static bool has_quantum_boost(void)
{
    vcpu_scheduling_info_t info;

    assert_ok(vcpu_info(vcpu_self(), VCPU_INFO_SCHEDULING, &info));
    return (info.flags & VCPU_HAS_QUANTUM_BOOST) != 0;
}

static void check_schedparam(int type, int value, int expected)
{
    int r = -1;

    assert_ok(proc_setschedparam(PROC_SELF, type, &value));
    assert_ok(proc_schedparam(PROC_SELF, type, &r));
    assert_int_eq(expected, r);
}

void proc_schedparam_test(int argc, char *argv[])
{
    vcpu_attr_t attr;

    // Values that are out of range are clamped
    check_schedparam(SCHED_QUANTUM_BOOST, 15, 15);
    check_schedparam(SCHED_QUANTUM_BOOST, 16, 15);
    check_schedparam(SCHED_QUANTUM_BOOST, 1000, 15);
    check_schedparam(SCHED_QUANTUM_BOOST, -1, 0);
    check_schedparam(SCHED_NICE, 63, 63);
    check_schedparam(SCHED_NICE, 64, 63);
    check_schedparam(SCHED_NICE, 1000, 63);
    check_schedparam(SCHED_NICE, -1, 0);


    // A vcpu keeps its quantum boost even if it uses up all of its quantum
    check_schedparam(SCHED_QUANTUM_BOOST, 6, 6);
    assert_true(has_quantum_boost());
    burn_cpu(1000);
    assert_true(has_quantum_boost());
    check_schedparam(SCHED_QUANTUM_BOOST, 0, 0);
    assert_false(has_quantum_boost());


    // Change the priority of vcpus that are ready to run while we are running
    gStopSpinning = false;
    atomic_int_store(&gSpinnerCount, 0);

    vcpu_attr_init(&attr);
    for (int i = 0; i < SPINNER_COUNT; i++) {
        assert_not_null(vcpu_acquire(spinner, NULL, &attr));
    }
    vcpu_attr_destroy(&attr);

    for (int i = 0; i < NICE_CHANGE_COUNT; i++) {
        const int nice = (i * 7) & 63;

        check_schedparam(SCHED_NICE, nice, nice);
        if ((i & 15) == 0) {
            // Let the spinners run
            delay_ms(20);
        }
    }

    check_schedparam(SCHED_NICE, 0, 0);
    gStopSpinning = true;
    for (int i = 0; i < 100 && atomic_int_load(&gSpinnerCount) < SPINNER_COUNT; i++) {
        delay_ms(50);
    }
    assert_int_eq(SPINNER_COUNT, atomic_int_load(&gSpinnerCount));
}
