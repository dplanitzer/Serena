// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "systemd.h"
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>


// The shell uses these signals to ask us to end the session.
// XXX Replace them with messages once we have a messaging system. This will allow us to
// XXX check whether the sender has the right to log out the user or shut down the machine
#define SIG_LOGOUT_REQUEST      SIG_USER_1
#define SIG_SHUTDOWN_REQUEST    SIG_USER_2


static int fail(const char* _Nonnull what)
{
    fiprintf(stderr, "systemd: %s: %s\n", what, strerror(errno));
    return SESSION_EXIT_FAILURE;
}

// Starts the login shell of the user. It inherits our terminal, working directory and
// environment. Returns the pid of the shell and -1 with errno set on failure.
static pid_t start_shell(const char* _Nonnull shellPath)
{
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv[3];

    argv[0] = shellPath;
    argv[1] = "--login";
    argv[2] = NULL;

    proc_spawnattr_init(&attr);
    proc_spawnattr_settype(&attr, SPAWN_GROUP_LEADER);
    proc_spawnattr_setobserved(&attr, true);

    const int r = proc_spawn(NULL, shellPath, argv, (const char**)environ, &attr, NULL, &res);

    const int saved_err = errno;
    proc_spawnattr_destroy(&attr);
    errno = saved_err;

    return (r == 0) ? res.pid : -1;
}

// Returns true if the shell with pid 'shellPid' has terminated and false if it is still
// alive. Stores the reason for the end of the session in 'exitCode' if it has terminated.
static bool has_shell_terminated(pid_t shellPid, int* _Nonnull exitCode)
{
    proc_waitres_t res;

    if (proc_wait(WAIT_FOR_TERMINATED, WAIT_PID, shellPid, WAIT_NONBLOCKING, &res) != 0) {
        if (errno == EAGAIN) {
            return false;
        }

        *exitCode = fail("waiting for the shell failed");
        return true;
    }

    // The user has ended the session if the shell has exited on its own. The exit
    // code is just the one of the last command or whatever the user has passed to the
    // 'exit' command
    if (res.reason == WAIT_REASON_EXITED) {
        *exitCode = SESSION_EXIT_LOGOUT;
    }
    else {
        fputs("systemd: the shell has terminated unexpectedly\n", stderr);
        *exitCode = SESSION_EXIT_FAILURE;
    }
    return true;
}

static bool is_shutdown_pending(void)
{
    sigset_t sigs;

    return (sig_pending(&sigs) == 0 && (sigs & sig_bit(SIG_SHUTDOWN_REQUEST)) != 0) ? true : false;
}

// Waits until the login shell terminates or a process in the session requests a logout
// or shutdown. Returns the reason for the end of the session (SESSION_EXIT_XXX).
static int wait_for_session_end(pid_t shellPid)
{
    const sigset_t set = sig_bit(SIG_CHILD) | sig_bit(SIG_LOGOUT_REQUEST) | sig_bit(SIG_SHUTDOWN_REQUEST);
    sigset_t sigs;
    int exitCode;

    for (;;) {
        if (sig_wait(set, 0, NULL, &sigs) != 0) {
            return fail("waiting for the end of the session failed");
        }

        // More than one signal may have arrived. A shutdown wins over everything else
        if ((sigs & sig_bit(SIG_SHUTDOWN_REQUEST)) != 0) {
            return SESSION_EXIT_SHUTDOWN;
        }
        if ((sigs & sig_bit(SIG_LOGOUT_REQUEST)) != 0) {
            exitCode = SESSION_EXIT_LOGOUT;
        }
        else if (!has_shell_terminated(shellPid, &exitCode)) {
            // SIG_CHILD also tells us that the shell was stopped or continued
            continue;
        }

        // Don't lose a shutdown request that has arrived in the meantime
        return (is_shutdown_pending()) ? SESSION_EXIT_SHUTDOWN : exitCode;
    }
}

// Called right before we exit, no matter why the session ends.
static void end_session(void)
{
    // XXX Do an orderly shutdown of all processes in the session here: ask them to
    // XXX terminate (something like SIGTERM), give them some time to do it and only then
    // XXX exit. For now the kernel simply terminates all our child processes when we exit
}

int run_user_manager(uid_t uid)
{
    proc_user_info_t info;

    // 'uid' tells users which systemd this is (e.g. in a list of processes). It
    // doesn't grant anything: login has already changed the user
    if (proc_info(PROC_SELF, PROC_INFO_USER, &info) != 0) {
        return fail("unable to get the user id");
    }
    if (info.uid != uid) {
        errno = EPERM;
        return fail("not running as the requested user");
    }

    const char* shellPath = getenv("SHELL");
    if (shellPath == NULL || *shellPath == '\0') {
        fputs("systemd: SHELL is not set\n", stderr);
        return SESSION_EXIT_FAILURE;
    }


    // Do this before we start the shell so that we don't miss a signal. SIG_CHILD tells
    // us that the shell has terminated
    if (sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN) != 0
        || sig_route(SIG_ROUTE_ADD, SIG_LOGOUT_REQUEST, SIG_TARGET_VCPU, VCPUID_MAIN) != 0
        || sig_route(SIG_ROUTE_ADD, SIG_SHUTDOWN_REQUEST, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        return fail("unable to route signals");
    }


    const pid_t shellPid = start_shell(shellPath);
    if (shellPid < 0) {
        return fail(shellPath);
    }

    const int exitCode = wait_for_session_end(shellPid);
    end_session();

    return exitCode;
}
