// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/filesystem.h>
#include <serena/process.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/signal.h>
#include <serena/vcpu.h>


#define LOGIN_PATH          "/System/Commands/login"
#define CONSOLE_PATH        "/dev/console"

// Halt the machine if login terminates this many times in a row without ever
// running for at least LOGIN_MIN_RUN_SECS seconds
#define MAX_LOGIN_FAILURES  5
#define LOGIN_MIN_RUN_SECS  10


// Writes 'str' to 'fd'. Errors are ignored since there is nothing we could do
// about them.
static void write_str(int fd, const char* _Nullable str)
{
    if (str) {
        (void)fd_write(fd, str, strlen(str));
    }
}

// Prints the given message to the console and halts the machine. Note that the
// kernel starts systemd without stdin, stdout and stderr and thus we have to
// open the console ourselves.
_Noreturn static void halt_machine(const char* _Nullable msg, const char* _Nullable param)
{
    const int fd = fs_open(NULL, CONSOLE_PATH, O_WRONLY);

    if (fd >= 0) {
        if (msg) {
            write_str(fd, "Error: ");
            write_str(fd, msg);
            if (param) {
                write_str(fd, ": ");
                write_str(fd, param);
            }
            write_str(fd, "\n");
        }
        write_str(fd, "Halting...\n");
        (void)fd_close(fd);
    }

    // Sleep instead of spinning so that we do not burn CPU time forever
    for (;;) {
        (void)clock_sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &NANOTIME_INF);
    }
    /* NOT REACHED */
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

static int start_proc(const char* _Nonnull procPath, const char* _Nonnull arg1)
{
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    const char* argv[3];

    argv[0] = procPath;
    argv[1] = arg1;
    argv[2] = NULL;

    // Spawn the process. Note that we create an empty spawn actions array
    // because we do not want to pass any fds to our child process and thus we
    // need to make sure that the default behavior (sharing stdio) doesn't kick
    // in. 
    proc_spawnattr_init(&attr);
    proc_spawnattr_settype(&attr, SPAWN_SESSION_LEADER);
    proc_spawn_actions_init(&actions);

    const int r = proc_spawn(NULL, procPath, argv, NULL, &attr, &actions, NULL);
    
    const int saved_err = errno;
    proc_spawn_actions_destroy(&actions);
    proc_spawnattr_destroy(&attr);
    errno = saved_err;

    return r;
}

int main(int argc, char *argv[])
{
    int failCount = 0;

    // Mount kernel object catalogs
    if (fs_mount(FS_MOUNT_CATALOG, FS_CATALOG_DEV, "/dev", "") != 0) {
        halt_machine("unable to mount /dev", strerror(errno));
        /* NOT REACHED */
    }
    if (fs_mount(FS_MOUNT_CATALOG, FS_CATALOG_TERM, "/term", "") != 0) {
        halt_machine("unable to mount /term", strerror(errno));
        /* NOT REACHED */
    }


    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that login
    // has terminated
    if (sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        halt_machine("unable to route SIG_CHILD", strerror(errno));
        /* NOT REACHED */
    }


    // Start login and restart it whenever it terminates. login is our only
    // child process.
    for (;;) {
        proc_waitres_t res;

        const time_t startTime = now_secs();
        if (start_proc(LOGIN_PATH, CONSOLE_PATH) != 0) {
            halt_machine("unable to start " LOGIN_PATH, strerror(errno));
            /* NOT REACHED */
        }

        // Wait for login to terminate. This also reaps it. A blocking
        // proc_wait() only fails with ECHILD, which means that login is gone
        // without us being able to reap it
        if (proc_wait(WAIT_FOR_TERMINATED, WAIT_ANY, 0, 0, &res) != 0) {
            halt_machine("waiting for login failed", strerror(errno));
            /* NOT REACHED */
        }

        // Avoid a tight restart loop if login keeps failing
        if (now_secs() - startTime < LOGIN_MIN_RUN_SECS) {
            failCount++;
        }
        else {
            failCount = 0;
        }
        if (failCount >= MAX_LOGIN_FAILURES) {
            halt_machine("login terminated repeatedly", NULL);
            /* NOT REACHED */
        }

        sleep_secs(1);
    }
    /* NOT REACHED */
}
