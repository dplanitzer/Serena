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
#include <serena/evm.h>
#include <serena/proc_event.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>
#include <serena/process.h>


// The shell sends PROC_EVT_LOGOUT_REQUEST or PROC_EVT_SHUTDOWN_REQUEST to ask us to end the
// session.
// XXX Replace them with messages once we have a messaging system. This will allow us to
// XXX check whether the sender has the right to log out the user or shut down the machine

// Number of event sources: logout, shutdown and the shell
#define EVENT_COUNT     3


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
    proc_childstate_t res;

    // The monitor reports every state change until we have picked it up. So we have to
    // take those that we aren't interested in too
    if (proc_waitchild(PROC_STATE_ANY, PROC_CHILD_PID, shellPid, PROC_WAIT_NONBLOCKING, &res) != 0) {
        if (errno == EAGAIN) {
            return false;
        }

        *exitCode = fail("waiting for the shell failed");
        return true;
    }
    if (res.state != PROC_STATE_TERMINATED) {
        return false;
    }

    // The user has ended the session if the shell has exited on its own. The exit
    // code is just the one of the last command or whatever the user has passed to the
    // 'exit' command
    if (res.reason == PROC_REASON_EXITED) {
        *exitCode = SESSION_EXIT_LOGOUT;
    }
    else {
        fputs("systemd: the shell has terminated unexpectedly\n", stderr);
        *exitCode = SESSION_EXIT_FAILURE;
    }
    return true;
}

static int add_source(int monitor, int type, int id)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = EVM_OP_ADD;
    chg.type = type;
    chg.id = id;

    return (evm_cntl(monitor, &chg, 1) == 1) ? 0 : -1;
}

static bool has_event(const evm_event_t* _Nonnull evts, int count, int type, int id)
{
    for (int i = 0; i < count; i++) {
        if (evts[i].type == type && evts[i].id == id) {
            return true;
        }
    }

    return false;
}

static bool is_shutdown_pending(int monitor)
{
    evm_event_t evts[EVENT_COUNT];
    const int count = evm_wait(monitor, evts, EVENT_COUNT, 0, NULL, 0, &NANOTIME_ZERO);

    return has_event(evts, count, EVM_SRC_PROC, PROC_EVT_SHUTDOWN_REQUEST);
}

// Waits until the login shell terminates or a process in the session requests a logout
// or shutdown. Returns the reason for the end of the session (SESSION_EXIT_XXX).
static int wait_for_session_end(int monitor, pid_t shellPid)
{
    evm_event_t evts[EVENT_COUNT];
    int exitCode;

    for (;;) {
        const int count = evm_wait(monitor, evts, EVENT_COUNT, 0, NULL, 0, NULL);
        if (count < 0) {
            return fail("waiting for the end of the session failed");
        }

        // More than one event may have arrived. A shutdown wins over everything else
        if (has_event(evts, count, EVM_SRC_PROC, PROC_EVT_SHUTDOWN_REQUEST)) {
            return SESSION_EXIT_SHUTDOWN;
        }
        if (has_event(evts, count, EVM_SRC_PROC, PROC_EVT_LOGOUT_REQUEST)) {
            exitCode = SESSION_EXIT_LOGOUT;
        }
        else if (!has_shell_terminated(shellPid, &exitCode)) {
            // The shell was only stopped or continued
            continue;
        }

        // Don't lose a shutdown request that has arrived in the meantime
        return (is_shutdown_pending(monitor)) ? SESSION_EXIT_SHUTDOWN : exitCode;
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


    // Do this before we start the shell so that we don't miss a request. The kernel closes
    // the monitor when we exit
    const int monitor = evm_create(0);
    if (monitor < 0
        || add_source(monitor, EVM_SRC_PROC, PROC_EVT_LOGOUT_REQUEST) != 0
        || add_source(monitor, EVM_SRC_PROC, PROC_EVT_SHUTDOWN_REQUEST) != 0) {
        return fail("unable to create the event monitor");
    }


    const pid_t shellPid = start_shell(shellPath);
    if (shellPid < 0) {
        return fail(shellPath);
    }

    // The shell may already have terminated. This is reported too
    if (add_source(monitor, EVM_SRC_CHILD, shellPid) != 0) {
        return fail("unable to monitor the shell");
    }

    const int exitCode = wait_for_session_end(monitor, shellPid);
    end_session();

    return exitCode;
}
