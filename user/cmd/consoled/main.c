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
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "Console.h"
#include "KeyMap.h"

// Displays a terminal. This means that consoled takes over the display and the
// keyboard, draws the output of the terminal and turns key presses into terminal
// input. systemd starts consoled and passes the controller end of the terminal as
// stdin. systemd keeps the controller end open too, and thus the terminal and the
// applications that use it live on if consoled terminates and is restarted.
//
// consoled uses two vcpus:
// - input:  /dev/hid -> key map -> terminal
// - main:   terminal -> escape sequence parser -> framebuffer. Blinks the cursor
//
// The vcpus don't share any state and thus no locks are needed. The main vcpu
// writes its terminal reports directly to the terminal. The terminal ensures that
// a report and a key press don't mix.

#define KERNEL_CONSOLE_PATH "/dev/console"

// Controller end of the terminal
#define TERM_FD             FD_STDIN

#define CURSOR_BLINK_MS     500

// Small on purpose: a Ctrl-C discards the output that is still in the terminal but
// not what we have already read. A line that consists of a single character needs
// 2 bytes and drawing it may scroll the whole screen.
#define OUTPUT_BUFFER_SIZE  128

extern const unsigned char gKeyMap_usa[];

static ConsoleRef   gConsole;
static int          gKernelConsoleFd = -1;  // The display is ours while this is open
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
                (void)fd_write(TERM_FD, buf, len);
            }
        }
    }
}

// Draws the output of the applications.
static void output_loop(void)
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

        if (fd_cntl(TERM_FD, IOCMD_TTY_READ_OUTPUT, &deadline, gOutputBuffer, sizeof(gOutputBuffer), &nread) == 0) {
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

int main(int argc, char *argv[])
{
    con_screen_t scr;
    int num;

    if (fd_cntl(TERM_FD, IOCMD_TTY_NUMBER, &num) != 0) {
        fail("stdin is not the controller end of a terminal");
    }


    // Take over the display. We get it for as long as 'gKernelConsoleFd' is open.
    // The kernel frees our graphics resources and gives the display back when we
    // terminate, no matter how
    gKernelConsoleFd = fs_open(NULL, KERNEL_CONSOLE_PATH, O_WRONLY);
    if (gKernelConsoleFd < 0 || fd_cntl(gKernelConsoleFd, IOCMD_TTY_TAKE_DISPLAY) != 0) {
        fail("unable to take over the display");
    }
    gConsole = Console_Create(TERM_FD);
    if (gConsole == NULL) {
        fail("unable to initialize the display");
    }
    Console_GetScreenSize(gConsole, &scr);
    if (fd_cntl(TERM_FD, IOCMD_TTY_SET_SCREEN, &scr) != 0) {
        fail("unable to set the terminal size");
    }


    // Take over the keyboard. The last one who opens the HID manager gets the
    // events
    gHidFd = fs_open(NULL, "/dev/hid", O_RDONLY);
    if (gHidFd < 0) {
        fail("unable to open /dev/hid");
    }
    if (start_vcpu(input_loop, VCPU_QOS_URGENT) != 0) {
        fail("unable to start the input vcpu");
    }


    (void)vcpu_setqos(NULL, VCPU_QOS_INTERACTIVE, VCPU_PRI_NORMAL);
    output_loop();


    // Only happens if reading from the terminal fails
    return EXIT_FAILURE;
}
