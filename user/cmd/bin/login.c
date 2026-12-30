// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <errno.h>
#include <flowterm.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/process.h>
#include <serena/tty.h>
#include <serena/uid.h>

// Logs a user in on a terminal. The system systemd starts login as the leader of a new
// session and passes the path of the terminal. The terminal belongs to root at this
// point. Login hands the terminal to the user, assumes the identity of the user and
// finally replaces itself with the systemd of the user, which starts the shell.
//
// Login exits if something goes wrong. The system systemd sees this as the end of the
// session no matter whether login or the user's systemd exits. It then takes the
// terminal back and starts login again.
//
// stderr is the kernel log. The user sees what login writes to stdout.

#define SYSTEMD_PATH        "/System/Commands/systemd"

// Terminal type. Must match the emulator that consoled uses.
#define TERM_NAME           "vt100"


// XXX hardcoded for now
static const uid_t      gUserId = 1000;
static const gid_t      gGroupId = 1000;
static const fs_perms_t gUmask = 0022;
static const char*      gUserName = "admin";
static const char*      gHomePath = "/Users/admin";
static const char*      gShellPath = "/System/Commands/shell";


_Noreturn static void fail(const char* _Nonnull what)
{
    fiprintf(stderr, "login: %s: %s\n", what, strerror(errno));
    exit(EXIT_FAILURE);
    /* NOT REACHED */
}

// Opens the terminal 'termPath' and makes it stdin and stdout. Returns another
// descriptor for the terminal that will become stderr of the user's session.
static int open_terminal(const char* _Nonnull termPath)
{
    // Every stdio descriptor gets its own I/O channel with just the access mode that it
    // needs
    const int in_fd = fs_open(NULL, termPath, O_RDONLY);
    const int out_fd = fs_open(NULL, termPath, O_WRONLY);
    const int err_fd = fs_open(NULL, termPath, O_WRONLY);

    if (in_fd < 0 || out_fd < 0 || err_fd < 0
        || fd_dup_to(in_fd, FD_STDIN) < 0
        || fd_dup_to(out_fd, FD_STDOUT) < 0) {
        fail(termPath);
        /* NOT REACHED */
    }
    (void)fd_close(in_fd);
    (void)fd_close(out_fd);

    // stdio has set up stdout for the kernel log
    (void)setvbuf(stdout, NULL, _IOLBF, 256);

    return err_fd;
}

// Undoes whatever the previous session has done to the terminal. This also makes sure
// that input which was meant for the previous session doesn't end up in ours. Errors
// are ignored because the user would still be able to use the terminal.
static void reset_terminal(void)
{
    static const tty_hotkey_t default_keys[TTY_HOTKEY_COUNT] = {
        {0x03, TTY_ACTION_INTERRUPT},   // Ctrl-C
        {0x1c, TTY_ACTION_QUIT},        // Ctrl-Backslash
        {0x1a, TTY_ACTION_SUSPEND},     // Ctrl-Z
        {0x04, TTY_ACTION_EOF},         // Ctrl-D
        {0x13, TTY_ACTION_XOFF},        // Ctrl-S
        {0x11, TTY_ACTION_XON}          // Ctrl-Q
    };

    // Turning the hot keys off resumes paused output
    (void)tty_setforeground(FD_STDIN, 0);
    (void)tty_setflags(FD_STDIN, FD_FOP_REMOVE, TTY_HOTKEYS);
    (void)tty_sethotkeys(FD_STDIN, default_keys, TTY_HOTKEY_COUNT);
    (void)tty_setflags(FD_STDIN, FD_FOP_REPLACE, TTY_DFLT_FLAGS);
    (void)tty_discard(FD_STDIN, TTY_DISCARD_INPUT);

    ft_reset();
}

static void print_banner(void)
{
    ft_fgcolor(&ft_ansi_cyan);
    ft_puts("Serena OS v0.11.0-beta\n");
    ft_fgcolor(&ft_ansi_default);
    ft_puts("Copyright 2023 - 2026, Dietmar Planitzer.\n\n");
}

// Sets up the environment variables of the user's session. TERM is already set.
static int setup_environment(void)
{
    return (setenv("HOME", gHomePath, 1) == 0
        && setenv("SHELL", gShellPath, 1) == 0
        && setenv("TMPDIR", "/tmp", 1) == 0) ? 0 : -1;
}

// Gives up the root identity and becomes the user. There is no way back.
static void become_user(const char* _Nonnull termPath)
{
    // Hand over the terminal while we are still root
    if (fs_setowner(NULL, termPath, gUserId, gGroupId) != 0) {
        fail("unable to change the owner of the terminal");
        /* NOT REACHED */
    }

    proc_setumask(gUmask);
    if (proc_setowner(gUserId, gGroupId) != 0) {
        fail("unable to change the user");
        /* NOT REACHED */
    }

    // Do this as the user because the user has to have access to it. The session is
    // still usable without a home directory
    if (proc_setcwd(gHomePath) != 0) {
        iprintf("Unable to change to %s: %s\n", gHomePath, strerror(errno));
    }
}

// Replaces login with the systemd of the user. It inherits our process id, session,
// identity, terminal and environment. 'term_fd' becomes its stderr.
_Noreturn static void exec_user_systemd(int term_fd)
{
    char arg[32];
    const char* argv[3];

    siprintf(arg, "--user=%u", gUserId);
    argv[0] = SYSTEMD_PATH;
    argv[1] = arg;
    argv[2] = NULL;

    // Keep the kernel log around in case the exec fails. It closes all descriptors
    // except stdin, stdout and stderr if it succeeds. This includes 'log_fd'
    (void)fflush(stdout);
    const int log_fd = fd_dup(FD_STDERR, FD_STDERR + 1);
    if (log_fd < 0 || fd_dup_to(term_fd, FD_STDERR) < 0) {
        fail("unable to set up stderr");
        /* NOT REACHED */
    }

    (void)proc_exec(NULL, SYSTEMD_PATH, argv, (const char**)environ);

    const int saved_err = errno;
    (void)fd_dup_to(log_fd, FD_STDERR);
    errno = saved_err;
    fail(SYSTEMD_PATH);
    /* NOT REACHED */
}

int main(int argc, char *argv[])
{
    proc_user_info_t info;

    // login <termPath>
    if (argc != 2) {
        fputs("usage: login <terminal>\n", stderr);
        return EXIT_FAILURE;
    }
    const char* termPath = argv[1];

    // Only root is able to log someone in. Check this first so that we don't touch the
    // terminal of a user who runs login from the shell
    if (proc_info(PROC_SELF, PROC_INFO_USER, &info) != 0) {
        fail("unable to get the user id");
        /* NOT REACHED */
    }
    if (info.uid != UID_ROOT) {
        errno = EPERM;
        fail("only systemd may start login");
        /* NOT REACHED */
    }


    const int term_fd = open_terminal(termPath);

    // flowterm needs to know the terminal type
    if (setenv("TERM", TERM_NAME, 1) != 0 || ft_init(0) != 0) {
        fail("unable to initialize the terminal");
        /* NOT REACHED */
    }
    reset_terminal();
    print_banner();


    // Log the user in
    iprintf("Logging in as %s...\n\n", gUserName);

    if (setup_environment() != 0) {
        fail("unable to set up the environment");
        /* NOT REACHED */
    }
    become_user(termPath);
    exec_user_systemd(term_fd);
    /* NOT REACHED */
}
