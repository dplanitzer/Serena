// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/console.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/filesystem.h>
#include <serena/process.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/signal.h>
#include <serena/vcpu.h>


// Shuts down the boot screen and initializes the kernel console
// XXX for now. Don't use outside of systemd.
extern int __coninit(void);


#define CONSOLED_PATH       "/System/Commands/consoled"
#define LOGIN_PATH          "/System/Commands/login"
#define CONSOLE_PATH        "/dev/console"

// Halt the machine if login terminates this many times in a row without ever
// running for at least LOGIN_MIN_RUN_SECS seconds
#define MAX_LOGIN_FAILURES  5
#define LOGIN_MIN_RUN_SECS  10

// Give up on consoled and use the kernel console if consoled terminates this many
// times in a row without ever running for at least CONSOLED_MIN_RUN_SECS seconds
#define MAX_CONSOLED_FAILURES   3
#define CONSOLED_MIN_RUN_SECS   10


static int      gTermFd = -1;   // Controller end of the terminal; -1 if the kernel console is used
static char     gTermPath[16];  // Path of what login should use as its terminal
static pid_t    gConsoledPid;   // 0 -> not running
static time_t   gConsoledStartTime;
static int      gConsoledFailCount;
static pid_t    gLoginPid;      // 0 -> not running
static time_t   gLoginStartTime;
static int      gLoginFailCount;


// Writes 'str' to 'fd'. Errors are ignored since there is nothing we could do
// about them.
static void write_str(int fd, const char* _Nullable str)
{
    if (str) {
        (void)fd_write(fd, str, strlen(str));
    }
}

// Prints the given message to the terminal and halts the machine. Note that the
// kernel starts systemd without stdin, stdout and stderr and thus we have to
// open the terminal ourselves. The kernel console discards its output while
// consoled is running. Thus we only use it if there is no terminal.
_Noreturn static void halt_machine(const char* _Nullable msg, const char* _Nullable param)
{
    const int fd = fs_open(NULL, (gTermFd >= 0) ? gTermPath : CONSOLE_PATH, O_WRONLY);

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

// Starts the program 'procPath' as the leader of a new session. 'fds' are the
// descriptors that the program should receive as stdin, stdout and stderr. It
// starts out without any descriptors if 'fds' is NULL. Returns the pid of the new
// process and -1 with errno set on failure.
static pid_t start_proc(const char* _Nonnull procPath, const char* _Nullable arg1, const int* _Nullable fds)
{
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    proc_spawnres_t res;
    const char* argv[3];
    int r = 0;

    argv[0] = procPath;
    argv[1] = arg1;
    argv[2] = NULL;

    // Note that we always create a spawn actions array, even if it is empty,
    // because the default behavior is to share our own stdio descriptors.
    proc_spawnattr_init(&attr);
    proc_spawnattr_settype(&attr, SPAWN_SESSION_LEADER);
    proc_spawn_actions_init(&actions);

    if (fds) {
        for (int i = FD_STDIN; i <= FD_STDERR && r == 0; i++) {
            r = proc_spawn_actions_share_fd(&actions, fds[i], i);
        }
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

// Creates the terminal for the console.
static int create_terminal(void)
{
    int num;

    gTermFd = fs_open(NULL, "/term/new", O_RDWR);
    if (gTermFd < 0) {
        return -1;
    }
    if (fd_cntl(gTermFd, IOCMD_TTY_NUMBER, &num) != 0) {
        return -1;
    }

    sprintf(gTermPath, "/term/%d", num);
    return 0;
}

// Starts consoled. Its error messages go to the kernel console.
static int start_consoled(void)
{
    int fds[3];

    const int con_fd = fs_open(NULL, CONSOLE_PATH, O_WRONLY);
    if (con_fd < 0) {
        return -1;
    }

    fds[FD_STDIN] = gTermFd;
    fds[FD_STDOUT] = con_fd;
    fds[FD_STDERR] = con_fd;
    gConsoledStartTime = now_secs();
    const pid_t pid = start_proc(CONSOLED_PATH, NULL, fds);

    const int saved_err = errno;
    (void)fd_close(con_fd);
    errno = saved_err;

    if (pid < 0) {
        return -1;
    }
    gConsoledPid = pid;
    return 0;
}

// Switches over to the kernel console because consoled doesn't work. This ends
// the login session since the applications would otherwise be stuck in a terminal
// that nobody can see. The main loop restarts login on the kernel console.
static void use_kernel_console(const char* _Nonnull reason)
{
    const int fd = fs_open(NULL, CONSOLE_PATH, O_WRONLY);

    if (fd >= 0) {
        write_str(fd, "Error: consoled: ");
        write_str(fd, reason);
        write_str(fd, "\nUsing the kernel console...\n\n");
        (void)fd_close(fd);
    }

    // login is the leader of its session
    if (gLoginPid > 0) {
        (void)sig_send(SIG_TARGET_SESSION, gLoginPid, SIG_FORCE_QUIT);
    }
    if (gTermFd >= 0) {
        (void)fd_close(gTermFd);
        gTermFd = -1;
    }
    strcpy(gTermPath, CONSOLE_PATH);
}

static void on_consoled_terminated(void)
{
    gConsoledPid = 0;

    if (now_secs() - gConsoledStartTime < CONSOLED_MIN_RUN_SECS) {
        gConsoledFailCount++;
    }
    else {
        gConsoledFailCount = 0;
    }
    if (gConsoledFailCount >= MAX_CONSOLED_FAILURES) {
        use_kernel_console("terminated repeatedly");
    }
}

static void on_login_terminated(void)
{
    gLoginPid = 0;

    // Avoid a tight restart loop if login keeps failing
    if (now_secs() - gLoginStartTime < LOGIN_MIN_RUN_SECS) {
        gLoginFailCount++;
    }
    else {
        gLoginFailCount = 0;
    }
    if (gLoginFailCount >= MAX_LOGIN_FAILURES) {
        halt_machine("login terminated repeatedly", NULL);
        /* NOT REACHED */
    }

    sleep_secs(1);
}

int main(int argc, char *argv[])
{
    // Mount kernel object catalogs
    if (fs_mount(FS_MOUNT_CATALOG, FS_CATALOG_DEV, "/dev", "") != 0) {
        halt_machine("unable to mount /dev", strerror(errno));
        /* NOT REACHED */
    }
    if (fs_mount(FS_MOUNT_CATALOG, FS_CATALOG_TERM, "/term", "") != 0) {
        halt_machine("unable to mount /term", strerror(errno));
        /* NOT REACHED */
    }


    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that a child
    // has terminated
    if (sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        halt_machine("unable to route SIG_CHILD", strerror(errno));
        /* NOT REACHED */
    }


    // XXX Temp. Fire up the kernel console. Creates /dev/console. We can't tell
    // the user about it if this fails
    if (__coninit() != 0) {
        halt_machine(NULL, NULL);
        /* NOT REACHED */
    }
    if (create_terminal() != 0) {
        use_kernel_console(strerror(errno));
    }


    // Start consoled and login and restart them whenever they terminate. They are
    // our only child processes. The login session survives a restart of consoled
    // because we keep the controller end of the terminal open.
    for (;;) {
        proc_waitres_t res;

        if (gTermFd >= 0 && gConsoledPid == 0 && start_consoled() != 0) {
            use_kernel_console(strerror(errno));
        }
        if (gLoginPid == 0) {
            gLoginStartTime = now_secs();
            gLoginPid = start_proc(LOGIN_PATH, gTermPath, NULL);
            if (gLoginPid < 0) {
                halt_machine("unable to start " LOGIN_PATH, strerror(errno));
                /* NOT REACHED */
            }
        }

        // Wait for a child to terminate. This also reaps it. A blocking
        // proc_wait() only fails with ECHILD, which means that our children are
        // gone without us being able to reap them
        if (proc_wait(WAIT_FOR_TERMINATED, WAIT_ANY, 0, 0, &res) != 0) {
            halt_machine("waiting for login failed", strerror(errno));
            /* NOT REACHED */
        }

        if (res.pid == gConsoledPid) {
            on_consoled_terminated();
        }
        else if (res.pid == gLoginPid) {
            on_login_terminated();
        }
    }
    /* NOT REACHED */
}
