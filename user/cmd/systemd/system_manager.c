// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "systemd.h"
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <ext/stdio.h>
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/filesystem.h>
#include <serena/host.h>
#include <serena/process.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/signal.h>
#include <serena/tty.h>
#include <serena/uid.h>
#include <serena/vcpu.h>


#define CONSOLED_PATH       "/System/Commands/consoled"
#define LOGIN_PATH          "/System/Commands/login"

// The kernel shows the exit code of systemd and the end of the kernel log in its fatal
// error message
enum {
    EXIT_MOUNT_DEV = 1,     // unable to mount /dev
    EXIT_MOUNT_TTY,         // unable to mount /tty
    EXIT_SIGNALS,           // unable to route SIG_CHILD
    EXIT_TERMINAL,          // unable to create a terminal
    EXIT_CONSOLED_START,    // unable to start consoled
    EXIT_CONSOLED_FAILED,   // consoled has terminated repeatedly
    EXIT_LOGIN_START,       // unable to start login
    EXIT_LOGIN_FAILED,      // login sessions have failed repeatedly
    EXIT_WAIT,              // unable to wait for consoled and login
    EXIT_LOG                // unable to open the kernel log
};

// Halt the machine if this many login sessions in a row fail in less than
// LOGIN_MIN_RUN_SECS seconds. A session that the user has ended is not a failure
#define MAX_LOGIN_FAILURES  5
#define LOGIN_MIN_RUN_SECS  10

// Halt the machine if consoled terminates this many times in a row without ever
// running for at least CONSOLED_MIN_RUN_SECS seconds
#define MAX_CONSOLED_FAILURES   3
#define CONSOLED_MIN_RUN_SECS   10


static int      gTermFd = -1;   // Controller end of the terminal
static char     gTermPath[16];  // Path of the application end of the terminal
static pid_t    gConsoledPid;   // 0 -> not running
static time_t   gConsoledStartTime;
static int      gConsoledFailCount;
static pid_t    gLoginPid;      // 0 -> not running
static time_t   gLoginStartTime;
static int      gLoginFailCount;


// Writes a message to the kernel log. All our child processes do the same with their
// error messages until a user has logged in.
static void log_msg(const char* _Nonnull format, ...)
{
    va_list ap;

    va_start(ap, format);
    fputs("systemd: ", stderr);
    vfiprintf(stderr, format, ap);
    fputc('\n', stderr);
    va_end(ap);
}

// Halts the machine. The kernel does this for us if we exit. Its fatal error message
// shows 'code' and the end of the kernel log.
_Noreturn static void halt_machine(int code, const char* _Nonnull msg, const char* _Nullable param)
{
    if (param) {
        log_msg("%s: %s", msg, param);
    }
    else {
        log_msg("%s", msg);
    }
    exit(code);
    /* NOT REACHED */
}

// Connects stdin to /dev/null and stdout and stderr to the kernel log. The kernel starts
// us without any descriptors. Returns 0 on success and -1 with errno set on failure.
static int open_log(void)
{
    // Every open returns the lowest free descriptor
    if (fs_open(NULL, "/dev/null", O_RDONLY) != FD_STDIN
        || fs_open(NULL, "/dev/klog", O_WRONLY) != FD_STDOUT
        || fd_dup_to(FD_STDOUT, FD_STDERR) != FD_STDERR
        || fdreopen(FD_STDERR, "w", stderr) == NULL) {
        return -1;
    }

    // Write whole lines
    (void)setvbuf(stderr, NULL, _IOLBF, 128);
    return 0;
}

static void sleep_secs(time_t secs)
{
    nanotime_t dly;

    dly.tv_sec = secs;
    dly.tv_nsec = 0;
    (void)clock_sleep(CLOCK_MONOTONIC, 0, &dly);
}

static time_t now_secs(void)
{
    nanotime_t now;

    if (clock_time(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return now.tv_sec;
}

// Starts the program 'procPath' as the leader of a new session. 'stdinFd' becomes its
// stdin. Its stdout and stderr are the kernel log. Returns the pid of the new process
// and -1 with errno set on failure.
static pid_t start_proc(const char* _Nonnull procPath, const char* _Nullable arg1, int stdinFd)
{
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    proc_spawnres_t res;
    const char* argv[3];
    int r;

    argv[0] = procPath;
    argv[1] = arg1;
    argv[2] = NULL;

    proc_spawnattr_init(&attr);
    proc_spawnattr_settype(&attr, SPAWN_SESSION_LEADER);
    proc_spawn_actions_init(&actions);

    r = proc_spawn_actions_share_fd(&actions, stdinFd, FD_STDIN);
    if (r == 0) {
        r = proc_spawn_actions_share_fd(&actions, FD_STDOUT, FD_STDOUT);
    }
    if (r == 0) {
        r = proc_spawn_actions_share_fd(&actions, FD_STDERR, FD_STDERR);
    }
    if (r == 0) {
        r = proc_spawn(NULL, procPath, argv, NULL, &attr, &actions, &res);
    }

    const int saved_err = errno;
    proc_spawn_actions_destroy(&actions);
    proc_spawnattr_destroy(&attr);
    errno = saved_err;

    return (r == 0) ? res.pid : -1;
}

static int start_consoled(void)
{
    gConsoledStartTime = now_secs();
    const pid_t pid = start_proc(CONSOLED_PATH, NULL, gTermFd);

    if (pid < 0) {
        return -1;
    }
    gConsoledPid = pid;
    return 0;
}

static void on_consoled_terminated(void)
{
    gConsoledPid = 0;
    log_msg("%s terminated", CONSOLED_PATH);

    if (now_secs() - gConsoledStartTime < CONSOLED_MIN_RUN_SECS) {
        gConsoledFailCount++;
    }
    else {
        gConsoledFailCount = 0;
    }
    if (gConsoledFailCount >= MAX_CONSOLED_FAILURES) {
        halt_machine(EXIT_CONSOLED_FAILED, CONSOLED_PATH " terminated repeatedly", NULL);
        /* NOT REACHED */
    }
}

static int start_login(void)
{
    gLoginStartTime = now_secs();
    const pid_t pid = start_proc(LOGIN_PATH, gTermPath, FD_STDIN);

    if (pid < 0) {
        return -1;
    }
    gLoginPid = pid;
    return 0;
}

// Takes the terminal back from the user who was logged in. Login has made this user the
// owner of the terminal, which means that the user was able to change the permissions.
static void reclaim_terminal(void)
{
    if (fs_setowner(NULL, gTermPath, UID_ROOT, GID_ROOT) != 0
        || fs_setperms(NULL, gTermPath, TTY_DFLT_PERMS) != 0) {
        log_msg("unable to reclaim %s: %s", gTermPath, strerror(errno));
    }
}

// The login session has ended. The login process was either still login or it has turned
// itself into the systemd of the user. All its child processes are gone too at this
// point. Returns true if a new login should be started and false if the user wants to shut
// down the machine.
static bool on_login_terminated(const proc_waitres_t* _Nonnull res)
{
    gLoginPid = 0;
    reclaim_terminal();

    if (res->reason == WAIT_REASON_EXITED && res->u.status == SESSION_EXIT_SHUTDOWN) {
        return false;
    }
    if (res->reason == WAIT_REASON_EXITED && res->u.status == SESSION_EXIT_LOGOUT) {
        // The user has ended the session
        gLoginFailCount = 0;
        return true;
    }


    log_msg("login session failed");

    // Avoid a tight restart loop if login keeps failing
    if (now_secs() - gLoginStartTime < LOGIN_MIN_RUN_SECS) {
        gLoginFailCount++;
    }
    else {
        gLoginFailCount = 0;
    }
    if (gLoginFailCount >= MAX_LOGIN_FAILURES) {
        halt_machine(EXIT_LOGIN_FAILED, "login sessions failed repeatedly", NULL);
        /* NOT REACHED */
    }

    sleep_secs(1);
    return true;
}

// Shows the message 'msg' on the terminal. No one else is using the terminal anymore
// once the login session has ended.
static void show_msg(const char* _Nonnull msg)
{
    const int fd = fs_open(NULL, gTermPath, O_RDWR);

    if (fd < 0) {
        log_msg("unable to open %s: %s", gTermPath, strerror(errno));
        return;
    }

    // The user may have paused the output. Turning the hot keys off resumes it
    (void)tty_enablehotkeys(fd, 0);
    if (fd_write(fd, msg, strlen(msg)) < 0) {
        log_msg("unable to write to %s: %s", gTermPath, strerror(errno));
    }
    (void)fd_close(fd);
}

// Shuts the system down. No one is logged in anymore at this point and we don't start
// login again. So there is no one left who could start new programs or write to a disk.
_Noreturn static void shutdown_system(void)
{
    // Consoled keeps running because it has to display the message
#if 1
    fs_sync();
    show_msg("It is now safe to turn power to your computer off.\n");
#else
    //XXX not yet. Fix fs_sync() to return a status
    if (fs_sync() == 0) {
        show_msg("It is now safe to turn power to your computer off.\n");
    }
    else {
        log_msg("unable to sync the disks: %s", strerror(errno));
        show_msg("Some data could not be written to disk.\n");
    }
#endif

    // Never returns because we are allowed to do this
    (void)host_shutdown(0);
    /* NOT REACHED */
}

_Noreturn void run_system_manager(void)
{
    // Mount kernel object catalogs. There is no log before /dev is mounted
    if (fs_mount(FS_MOUNT_CATALOG, FS_CATALOG_DEV, "/dev", "") != 0) {
        exit(EXIT_MOUNT_DEV);
        /* NOT REACHED */
    }
    if (open_log() != 0) {
        exit(EXIT_LOG);
        /* NOT REACHED */
    }
    if (fs_mount(FS_MOUNT_CATALOG, FS_CATALOG_TTY, "/tty", "") != 0) {
        halt_machine(EXIT_MOUNT_TTY, "unable to mount /tty", strerror(errno));
        /* NOT REACHED */
    }


    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that a child
    // has terminated
    if (sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        halt_machine(EXIT_SIGNALS, "unable to route SIG_CHILD", strerror(errno));
        /* NOT REACHED */
    }


    // Create the terminal for the console. It belongs to us until a user logs in
    gTermFd = tty_create(gTermPath, sizeof(gTermPath), TTY_DFLT_PERMS);
    if (gTermFd < 0) {
        halt_machine(EXIT_TERMINAL, "unable to create a terminal", strerror(errno));
        /* NOT REACHED */
    }


    // Start consoled and login and restart them whenever they terminate. They are
    // our only child processes. The login session survives a restart of consoled
    // because we keep the controller end of the terminal open.
    for (;;) {
        proc_waitres_t res;

        if (gConsoledPid == 0 && start_consoled() != 0) {
            halt_machine(EXIT_CONSOLED_START, "unable to start " CONSOLED_PATH, strerror(errno));
            /* NOT REACHED */
        }
        if (gLoginPid == 0 && start_login() != 0) {
            halt_machine(EXIT_LOGIN_START, "unable to start " LOGIN_PATH, strerror(errno));
            /* NOT REACHED */
        }

        // Wait for a child to terminate. This also reaps it. A blocking
        // proc_wait() only fails with ECHILD, which means that our children are
        // gone without us being able to reap them
        if (proc_wait(WAIT_FOR_TERMINATED, WAIT_ANY, 0, 0, &res) != 0) {
            halt_machine(EXIT_WAIT, "waiting for login failed", strerror(errno));
            /* NOT REACHED */
        }

        if (res.pid == gConsoledPid) {
            on_consoled_terminated();
        }
        else if (res.pid == gLoginPid) {
            if (!on_login_terminated(&res)) {
                shutdown_system();
                /* NOT REACHED */
            }
        }
    }
    /* NOT REACHED */
}
