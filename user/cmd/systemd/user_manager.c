// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "systemd.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>


static int fail(const char* _Nonnull what)
{
    fiprintf(stderr, "systemd: %s: %s\n", what, strerror(errno));
    return EXIT_FAILURE;
}

// Starts the login shell of the user. It inherits our terminal, working directory and
// environment. Returns the pid of the shell and -1 with errno set on failure.
static pid_t start_shell(const char* _Nonnull shellPath)
{
    proc_spawnattr_t attr;
    proc_spawnres_t res;
    const char* argv[3];

    argv[0] = shellPath;
    argv[1] = "-l";
    argv[2] = NULL;

    proc_spawnattr_init(&attr);
    proc_spawnattr_settype(&attr, SPAWN_GROUP_LEADER);

    const int r = proc_spawn(NULL, shellPath, argv, (const char**)environ, &attr, NULL, &res);

    const int saved_err = errno;
    proc_spawnattr_destroy(&attr);
    errno = saved_err;

    return (r == 0) ? res.pid : -1;
}

int run_user_manager(uid_t uid)
{
    proc_user_info_t info;
    proc_waitres_t res;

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
        return EXIT_FAILURE;
    }


    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that a child
    // has terminated
    if (sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        return fail("unable to route SIG_CHILD");
    }


    // The session lasts for as long as the login shell is running. The kernel
    // terminates all our remaining child processes when we exit
    const pid_t shellPid = start_shell(shellPath);
    if (shellPid < 0) {
        return fail(shellPath);
    }

    if (proc_wait(WAIT_FOR_TERMINATED, WAIT_PID, shellPid, 0, &res) != 0) {
        return fail("waiting for the shell failed");
    }

    // The user has ended the session if the shell has exited on its own. The exit
    // code is just the one of the last command or whatever the user has passed to the
    // 'exit' command
    if (res.reason != WAIT_REASON_EXITED) {
        fputs("systemd: the shell has terminated unexpectedly\n", stderr);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
