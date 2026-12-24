// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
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
#include <serena/hid.h>
#include <serena/proc_spawn.h>
#include <serena/proc_wait.h>
#include <serena/process.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "Console.h"
#include "KeyMap.h"

// usage: consoled [program [argument ...]]
//
// Creates a new terminal, takes over the display and the keyboard and runs
// 'program' (default: the shell) in the terminal. Terminates once the program has
// terminated. The kernel console takes the display back at this point.
//
// consoled uses three vcpus:
// - main:   starts everything and then waits for the program to terminate
// - input:  /dev/hid -> key map -> terminal
// - output: terminal -> escape sequence parser -> framebuffer. Blinks the cursor
//
// The input and output vcpus don't share any state and thus no locks are needed.
// The output vcpu writes its terminal reports directly to the terminal. The
// terminal ensures that a report and a key press don't mix.

#define KERNEL_CONSOLE_PATH "/dev/console"
#define SHELL_PATH          "/System/Commands/shell"

#define CURSOR_BLINK_MS     500
#define OUTPUT_BUFFER_SIZE  1024

extern const unsigned char gKeyMap_usa[];

static ConsoleRef   gConsole;
static int          gKernelConsoleFd = -1;  // The display is ours while this is open
static int          gTermFd = -1;           // Controller end of the terminal
static int          gHidFd = -1;
static char         gOutputBuffer[OUTPUT_BUFFER_SIZE];


// Prints an error message and exits. Gives the display back first because the
// kernel console discards its output as long as the display is ours.
_Noreturn static void fail(const char* _Nonnull what)
{
    const int err = errno;

    Console_Destroy(gConsole);
    if (gHidFd >= 0) {
        fd_close(gHidFd);
    }
    if (gKernelConsoleFd >= 0) {
        fd_close(gKernelConsoleFd);
    }

    fprintf(stderr, "consoled: %s: %s\n", what, strerror(err));
    exit(EXIT_FAILURE);
}


// Turns key presses into characters.
static void input_loop(void* _Nullable arg)
{
    const KeyMap* keyMap = (const KeyMap*)gKeyMap_usa;
    char buf[kKeyMap_MaxByteSequenceLength];
    hid_event_t evt;

    while (fd_cntl(gHidFd, HID_CMD_GET_EVENT, &NANOTIME_INF, &evt) == 0) {
        if (evt.type == HID_EVENT_KEY_DOWN) {
            const ssize_t len = KeyMap_Map(keyMap, &evt.data.key, buf, sizeof(buf));

            if (len > 0) {
                (void)fd_write(gTermFd, buf, len);
            }
        }
    }
}

// Draws the output of the applications.
static void output_loop(void* _Nullable arg)
{
    nanotime_t interval, now, deadline;
    ssize_t nread;

    nanotime_from_ms(&interval, CURSOR_BLINK_MS);

    for (;;) {
        if (Console_IsTextCursorBlinking(gConsole)) {
            clock_time(CLOCK_MONOTONIC, &now);
            nanotime_add(&deadline, &now, &interval);
        }
        else {
            deadline = NANOTIME_INF;
        }

        if (fd_cntl(gTermFd, IOCMD_TTY_READ_OUTPUT, &deadline, gOutputBuffer, sizeof(gOutputBuffer), &nread) == 0) {
            Console_Write(gConsole, gOutputBuffer, nread);
        }
        else if (errno == ETIMEDOUT) {
            Console_BlinkTextCursor(gConsole);
        }
        else {
            break;
        }
    }
}

static int start_vcpu(vcpu_func_t _Nonnull func, int qos)
{
    vcpu_attr_t attr;

    vcpu_attr_init(&attr);
    vcpu_attr_setqos(&attr, qos, VCPU_PRI_NORMAL);
    const vcpu_t vp = vcpu_acquire(func, NULL, &attr);
    vcpu_attr_destroy(&attr);

    return (vp) ? 0 : -1;
}

// Starts the program with the application end of terminal 'num' as stdin, stdout
// and stderr. Returns 0 on success and -1 with errno set on failure.
// stdin gets a descriptor of its own because a program may turn on O_NONBLOCK for
// its input. This must not make its output non-blocking too since the program
// would then lose output whenever the terminal's output buffer is full.
static int start_program(int num, const char* _Nullable argv[], pid_t* _Nonnull pid)
{
    char path[16];
    proc_spawnattr_t attr;
    proc_spawn_actions_t actions;
    proc_spawnres_t res;

    sprintf(path, "/term/%d", num);
    const int in_fd = fs_open(NULL, path, O_RDONLY);
    if (in_fd < 0) {
        return -1;
    }
    const int out_fd = fs_open(NULL, path, O_WRONLY);
    if (out_fd < 0) {
        const int err = errno;

        fd_close(in_fd);
        errno = err;
        return -1;
    }

    proc_spawnattr_init(&attr);
    proc_spawnattr_settype(&attr, SPAWN_GROUP_LEADER);
    proc_spawn_actions_init(&actions);

    int r = -1;
    if (proc_spawn_actions_share_fd(&actions, in_fd, FD_STDIN) == 0
        && proc_spawn_actions_share_fd(&actions, out_fd, FD_STDOUT) == 0
        && proc_spawn_actions_share_fd(&actions, out_fd, FD_STDERR) == 0) {
        r = proc_spawn(NULL, argv[0], argv, (const char**)environ, &attr, &actions, &res);
    }

    const int saved_err = errno;
    proc_spawn_actions_destroy(&actions);
    proc_spawnattr_destroy(&attr);
    fd_close(out_fd);
    fd_close(in_fd);
    errno = saved_err;

    if (r == 0) {
        *pid = res.pid;
    }
    return r;
}

int main(int argc, char *argv[])
{
    const char* shell_argv[2] = { SHELL_PATH, NULL };
    const char** prog_argv = (argc > 1) ? (const char**)&argv[1] : shell_argv;
    con_screen_t scr;
    proc_waitres_t ps;
    pid_t pid;
    int num;

    // Enable SIG_CHILD reception. proc_wait() relies on it to learn that the
    // program has terminated
    if (sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN) != 0) {
        fail("unable to route SIG_CHILD");
    }


    // Create the terminal
    gTermFd = fs_open(NULL, "/term/new", O_RDWR);
    if (gTermFd < 0 || fd_cntl(gTermFd, IOCMD_TTY_NUMBER, &num) != 0) {
        fail("unable to create a terminal");
    }


    // Take over the display. We get it for as long as 'gKernelConsoleFd' is open.
    // The kernel frees our graphics resources and gives the display back when we
    // terminate, no matter how
    gKernelConsoleFd = fs_open(NULL, KERNEL_CONSOLE_PATH, O_WRONLY);
    if (gKernelConsoleFd < 0 || fd_cntl(gKernelConsoleFd, IOCMD_TTY_TAKE_DISPLAY) != 0) {
        fail("unable to take over the display");
    }
    gConsole = Console_Create(gTermFd);
    if (gConsole == NULL) {
        fail("unable to initialize the display");
    }
    Console_GetScreenSize(gConsole, &scr);
    if (fd_cntl(gTermFd, IOCMD_TTY_SET_SCREEN, &scr) != 0) {
        fail("unable to set the terminal size");
    }


    // Take over the keyboard. The last one who opens the HID manager gets the
    // events
    gHidFd = fs_open(NULL, "/dev/hid", O_RDONLY);
    if (gHidFd < 0) {
        fail("unable to open /dev/hid");
    }


    // Start the program first. The output vcpu owns the console once it is
    // running and fail() must not touch it anymore
    if (start_program(num, prog_argv, &pid) != 0) {
        fail(prog_argv[0]);
    }
    if (start_vcpu(input_loop, VCPU_QOS_URGENT) != 0) {
        fail("unable to start the input vcpu");
    }
    if (start_vcpu(output_loop, VCPU_QOS_INTERACTIVE) != 0) {
        fail("unable to start the output vcpu");
    }


    // Only fails if the program is gone already
    (void)proc_wait(WAIT_FOR_TERMINATED, WAIT_PID, pid, 0, &ps);

    return EXIT_SUCCESS;
}
