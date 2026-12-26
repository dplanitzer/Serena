// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <ext/nanotime.h>
#include <kpi/syslimits.h>
#include <serena/_syscall.h>
#include <serena/clock.h>
#include <serena/dir.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/host.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"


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

    argv2[0] = "ctest";
    argv2[1] = "list";
    argv2[2] = NULL;

    assert_ok(proc_exec(NULL, argv2[0], argv2, NULL));
}


////////////////////////////////////////////////////////////////////////////////
// proc_exec_vcpu_test

static void exec_from_vcpu(void* _Nullable arg)
{
    const char* argv2[3];

    argv2[0] = "ctest";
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
    attr.stack_size = 16384;
    assert_not_null(vcpu_acquire(exec_from_vcpu, NULL, &attr));
}


////////////////////////////////////////////////////////////////////////////////
// proc_wd_test

#define CTEST_DIR   "/Users/admin"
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

    FILE* fp = fopen(argv[2], "r");
    assert_not_null(fp);
    fclose(fp);
}

static void create_script(void)
{
    FILE* fp = fopen("/tmp/" SCRIPT_NAME, "w");

    assert_not_null(fp);
    assert_true(fputs("#!" CTEST_DIR "/ctest proc_wd_script\n", fp) >= 0);
    assert_ok(fclose(fp));
    assert_ok(fs_setperms(NULL, "/tmp/" SCRIPT_NAME, fs_perms_from_octal(0755)));
}

static void wait_for_child(pid_t pid)
{
    proc_waitres_t ps;

    assert_ok(proc_wait(WAIT_FOR_TERMINATED, WAIT_PID, pid, 0, &ps));
    assert_int_eq(WAIT_REASON_EXITED, ps.reason);
    assert_int_eq(0, ps.u.status);
}

void proc_wd_test(int argc, char *argv[])
{
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    proc_spawnres_t res;
    const char* argv2[4];

    argv2[0] = "ctest";
    argv2[1] = "proc_wd_child";
    argv2[2] = "/tmp";
    argv2[3] = NULL;

    // Move to a directory that doesn't contain ctest
    dir_t wd = fs_open_directory(NULL, CTEST_DIR);
    assert_not_null(wd);
    assert_ok(proc_setcwd("/tmp"));
    assert_ok(proc_spawnattr_init(&attr));

    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that a child
    // has terminated
    assert_ok(sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, vcpu_id(vcpu_self())));


    // Not found without the working directory override
    errno = 0;
    assert_int_eq(-1, proc_spawn(NULL, "ctest", argv2, NULL, &attr, NULL, &res));
    assert_int_eq(ENOENT, errno);
    assert_int_eq(SPAWN_PHASE_EXEC, res.err_phase);

    errno = 0;
    assert_int_eq(-1, proc_exec(NULL, "ctest", argv2, NULL));
    assert_int_eq(ENOENT, errno);


    // Found with it. The child still inherits our current working directory
    assert_ok(proc_spawn(wd, "ctest", argv2, NULL, &attr, NULL, &res));
    wait_for_child(res.pid);


    // A spawn action changes the current working directory of the child but not
    // where the executable is looked up
    argv2[2] = "/System";
    assert_ok(proc_spawn_actions_init(&actions));
    assert_ok(proc_spawn_actions_share_stdio(&actions));
    assert_ok(proc_spawn_actions_setcwd(&actions, "/System"));
    assert_ok(proc_spawn(wd, "ctest", argv2, NULL, &attr, &actions, &res));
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
    const int fd = fs_open(wd, "ctest", O_RDONLY);
    assert_int_ge(0, fd);
    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_spawn, fd, "ctest", argv2, NULL, &attr, NULL, &res));
    assert_int_eq(ENOTDIR, errno);
    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_exec, fd, "ctest", argv2, NULL));
    assert_int_eq(ENOTDIR, errno);
    assert_ok(fd_close(fd));

    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_spawn, fd, "ctest", argv2, NULL, &attr, NULL, &res));
    assert_int_eq(EBADF, errno);
    errno = 0;
    assert_int_eq(-1, (int)_syscall(SC_proc_exec, fd, "ctest", argv2, NULL));
    assert_int_eq(EBADF, errno);

    assert_ok(proc_spawnattr_destroy(&attr));
    assert_ok(sig_route(SIG_ROUTE_DEL, SIG_CHILD, SIG_TARGET_VCPU, vcpu_id(vcpu_self())));


    // Replaces this process. The new image prints the final "ok"
    argv2[2] = "/tmp";
    proc_exec(wd, "ctest", argv2, NULL);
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
