//
//  login.c
//  cmds
//
//  Created by Dietmar Planitzer on 7/8/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <flowterm.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <ext/stdio.h>
#include <serena/clock.h>
#include <serena/file.h>
#include <serena/process.h>
#include <serena/proc_wait.h>
#include <serena/signal.h>
#include <serena/proc_spawn.h>
#include <serena/vcpu.h>


// Shut down the boot screen and initialize the kernel VT100 console
// XXX for now. Don't use outside of login.
extern int __coninit(void);


// Halt the machine if the shell fails this many times in a row
#define MAX_SHELL_FAILURES  2


_Noreturn static void halt_machine(const char* _Nullable msg, const char* _Nullable param)
{
    if (msg) {
        fputs(msg, stdout);
        if (param) {
            fputs(param, stdout);
        }
        putchar('\n');
    }

    puts("Halting...");
    fflush(stdout);

    // Sleep instead of spinning so that we do not burn CPU time forever
    for (;;) {
        (void)clock_sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &NANOTIME_INF);
    }
    /* NOT REACHED */
}

static char* _Nullable env_alloc(const char* _Nonnull key, const char* _Nonnull value)
{
    const size_t keyLen = strlen(key);
    const size_t valLen = strlen(value);
    const size_t kvLen = keyLen + 1 + valLen;
    char* ep = malloc(kvLen + 1);

    if (ep) {
        memcpy(ep, key, keyLen);
        ep[keyLen] = '=';
        memcpy(&ep[keyLen + 1], value, valLen);
        ep[kvLen] = '\0';
    }
    return ep;
}

// Spawns the shell. Returns the pid of the shell on success and -1 with errno
// set on failure.
static pid_t start_shell(const char* _Nonnull shellPath, const char* _Nonnull homePath)
{
    proc_spawnattr_t sa;
    proc_spawnres_t sres;
    const char* argv[3];
    char* envp[5];
    int r = -1;
    
    argv[0] = shellPath;
    argv[1] = "-l";
    argv[2] = NULL;

    envp[0] = env_alloc("HOME", homePath);
    envp[1] = env_alloc("SHELL", shellPath);
    envp[2] = env_alloc("TERM", "vt100");
    envp[3] = env_alloc("TMPDIR", "/tmp");
    envp[4] = NULL;

    if (envp[0] && envp[1] && envp[2] && envp[3]) {
        proc_spawnattr_init(&sa);
        proc_spawnattr_settype(&sa, SPAWN_GROUP_LEADER);
        proc_spawnattr_setumask(&sa, 0022); //XXX hardcoded for now
        proc_spawnattr_setuid(&sa, 1000);   //XXX hardcoded for now
        proc_spawnattr_setgid(&sa, 1000);   //XXX hardcoded for now

        // Spawn the shell
        r = proc_spawn(shellPath, argv, (const char**)envp, &sa, NULL, &sres);

        const int saved_err = errno;
        proc_spawnattr_destroy(&sa);
        errno = saved_err;
    }
    else {
        errno = ENOMEM;
    }

    for (int i = 0; i < 4; i++) {
        free(envp[i]);
    }

    return (r == 0) ? sres.pid : -1;
}

// Log the user in and run the shell until it terminates. This means:
// - set the home directory to the user's directory
// - set up the environment variables
// - start the user's shell
// Returns true if the shell exited with a success status and false otherwise.
static bool login_user(void)
{
    const char* homePath = "/Users/admin";
    const char* shellPath = "/System/Commands/shell";
    proc_waitres_t ps;

    puts("Logging in as admin...\n");

    // Make the current directory the user's home directory
    if (proc_setcwd(homePath) != 0) {
        iprintf("Unable to change to %s: %s\n", homePath, strerror(errno));
    }

    const pid_t pid = start_shell(shellPath, homePath);
    if (pid < 0) {
        halt_machine("Error: ", strerror(errno));
        /* NOT REACHED */
    }

    // Wait for the shell to terminate. This also reaps it
    if (proc_wait(WAIT_FOR_TERMINATED, WAIT_PID, pid, 0, &ps) != 0) {
        halt_machine("Error: ", strerror(errno));
        /* NOT REACHED */
    }

    return (ps.reason == WAIT_REASON_EXITED && ps.u.status == EXIT_SUCCESS);
}

// Opens the console 'termPath' as stdin, stdout and stderr. Returns 0 on
// success and -1 with errno set on failure.
static int open_console(const char* _Nonnull termPath)
{
    static const int mode[3] = { O_RDONLY, O_WRONLY, O_WRONLY };

    for (int fd = FD_STDIN; fd <= FD_STDERR; fd++) {
        // The kernel starts us without any open descriptors. Thus fs_open()
        // should return the lowest free descriptor
        const int nfd = fs_open(NULL, termPath, mode[fd - FD_STDIN]);

        if (nfd < 0) {
            return -1;
        }
        if (nfd != fd) {
            errno = EBADF;
            return -1;
        }
    }

    if (fdreopen(FD_STDIN, "r", stdin) == NULL
        || fdreopen(FD_STDOUT, "w", stdout) == NULL
        || fdreopen(FD_STDERR, "w", stderr) == NULL) {
        return -1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    int failCount = 0;

    // login <termPath>
    if (argc < 2) {
        exit(EXIT_FAILURE);
        /* NOT REACHED */
    }
    const char* termPath = argv[1];    

    // Just exit if the console channels already exist, which means that the
    // user is already logged in
    if (fd_type(FD_STDIN) > FD_TYPE_INVALID) {
        exit(EXIT_FAILURE);
        /* NOT REACHED */
    }


    // XXX Temp. Fire up the kernel VT100 console. Initialize stdin, stdout and
    // stderr. We can not print an error message if this fails. Just exit and
    // let systemd deal with it.
    if (__coninit() != 0 || open_console(termPath) != 0) {
        exit(EXIT_FAILURE);
        /* NOT REACHED */
    }


    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that the
    // shell has terminated
    if (sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        halt_machine("Error: ", strerror(errno));
        /* NOT REACHED */
    }
    

    if (ft_init(0) != 0) {
        halt_machine("Error: ", strerror(errno));
        /* NOT REACHED */
    }

    ft_fgcolor(&ft_ansi_cyan);
    ft_puts("Serena OS v0.10.0-beta\n");
    ft_fgcolor(&ft_ansi_default);
    ft_puts("Copyright 2023 - 2026, Dietmar Planitzer.\n\n");
    

    // Log the user in and restart the shell whenever it terminates. Halt the
    // machine if the shell fails too often in a row.
    for (;;) {
        if (login_user()) {
            failCount = 0;
        }
        else {
            failCount++;
        }

        if (failCount >= MAX_SHELL_FAILURES) {
            halt_machine("Error: unexpected repeated shell termination", NULL);
            /* NOT REACHED */
        }
    }
    /* NOT REACHED */
}
