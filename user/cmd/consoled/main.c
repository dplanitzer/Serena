// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <ext/stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/hid.h>
#include <serena/tty.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "console.h"
#include "deadkey.h"
#include "keymap.h"

// Displays a terminal. This means that consoled takes over the display and the
// keyboard, draws the output of the terminal and turns key presses into terminal
// input. systemd starts consoled and passes the controller end of the terminal as
// stdin and the kernel log as stderr. systemd keeps the controller end open too, and
// thus the terminal and the applications that use it live on if consoled terminates
// and is restarted.
//
// consoled uses two vcpus:
// - input:  /dev/hid -> key map -> dead keys -> terminal emulator -> terminal
// - main:   terminal -> escape sequence parser -> framebuffer. Blinks the cursor
//
// The input vcpu only reads which terminal emulator is active and the flags that affect
// the keyboard: keypad and cursor key mode and auto-repeat. These are single words and
// emulators are not freed before consoled terminates. Thus no locks are needed. The
// main vcpu writes its terminal reports directly to the terminal. The terminal ensures
// that a report and a key press don't mix.

// Controller end of the terminal
#define TERM_FD             FD_STDIN

// Terminal emulator that we start in. This should match the TERM environment
// variable that login sets up.
#define EMU_NAME            "vt100"

#define CURSOR_BLINK_MS     500

// Small on purpose: a Ctrl-C discards the output that is still in the terminal but
// not what we have already read. Not too small though because the console combines
// the scrolling of all the lines that are in the buffer.
#define OUTPUT_BUFFER_SIZE  512

extern const unsigned char gKeyMap_usa[];

static struct con*  g_con;
static int          g_hid_fd = -1;
static char         g_output_buffer[OUTPUT_BUFFER_SIZE];


// Prints an error message and exits. stderr is the kernel log because no one would be
// able to see the message on the terminal that we display.
_Noreturn static void fail(const char* _Nonnull what)
{
    const int err = errno;

    con_destroy(g_con);
    if (g_hid_fd >= 0) {
        fd_close(g_hid_fd);
    }

    fiprintf(stderr, "consoled: %s: %s\n", what, strerror(err));
    exit(EXIT_FAILURE);
}


// Turns key presses into the byte sequences that the terminal emulator defines.
static void input_loop(void* _Nullable arg)
{
    const struct keymap* map = (const struct keymap*)gKeyMap_usa;
    char buf[CON_MAX_KEY_SEQ_LENGTH];
    char32_t chars[DEADKEY_MAX_CHARS];
    struct deadkey deadkey;
    hid_event_t evt;

    deadkey_init(&deadkey);

    while (fd_cntl(g_hid_fd, HID_CMD_GET_EVENT, &NANOTIME_INF, &evt) == 0) {
        if (evt.type == HID_EVENT_KEY_DOWN && (!evt.data.key.isRepeat || con_is_auto_repeat(g_con))) {
            const char32_t ch = keymap_map(map, &evt.data.key);

            if (ch != KEYMAP_NO_CHAR) {
                const size_t nchars = deadkey_map(&deadkey, ch, evt.data.key.isRepeat != 0, chars);

                for (size_t i = 0; i < nchars; i++) {
                    const size_t len = con_map_key(g_con, chars[i], evt.data.key.flags, buf);

                    if (len > 0) {
                        (void)fd_write(TERM_FD, buf, len);
                    }
                }
            }
        }
    }
}

// Draws the output of the applications. The text is drawn right away. The colors and the
// text cursor are updated once per frame at most, no matter how much output there is: right
// away if the last update was at least one frame ago, and one frame after the last update
// otherwise.
static void output_loop(void)
{
    nanotime_t blink_interval, frame_interval, now, deadline;
    nanotime_t blink_deadline = NANOTIME_ZERO;
    nanotime_t frame_deadline = NANOTIME_ZERO;  // Don't update the display before this time
    nanotime_t bell_deadline;
    bool needs_update = false;

    nanotime_from_ms(&blink_interval, CURSOR_BLINK_MS);
    con_get_frame_interval(g_con, &frame_interval);
    clock_time(CLOCK_MONOTONIC, &now);

    for (;;) {
        // The blink interval starts over with every write
        if (!con_is_cursor_blinking(g_con)) {
            blink_deadline = NANOTIME_INF;
        }
        else if (!nanotime_isset(&blink_deadline) || nanotime_eq(&blink_deadline, &NANOTIME_INF)) {
            nanotime_add(&blink_deadline, &now, &blink_interval);
        }

        // Wait for output or for whatever has to be done first
        deadline = blink_deadline;
        if (con_get_bell_deadline(g_con, &bell_deadline) && nanotime_lt(&bell_deadline, &deadline)) {
            deadline = bell_deadline;
        }
        if (needs_update && nanotime_lt(&frame_deadline, &deadline)) {
            deadline = frame_deadline;
        }

        const ssize_t nread = tty_read_output(TERM_FD, &deadline, g_output_buffer, sizeof(g_output_buffer));
        if (nread < 0 && errno != ETIMEDOUT) {
            break;
        }


        if (nread >= 0) {
            con_write(g_con, g_output_buffer, nread);
            blink_deadline = NANOTIME_ZERO;
            needs_update = true;
        }

        // The read doesn't time out while there is output. So always check everything
        clock_time(CLOCK_MONOTONIC, &now);
        if (nanotime_isset(&blink_deadline) && nanotime_ge(&now, &blink_deadline)) {
            con_blink_cursor(g_con);
            blink_deadline = NANOTIME_ZERO;
            needs_update = true;
        }
        if (con_get_bell_deadline(g_con, &bell_deadline) && nanotime_ge(&now, &bell_deadline)) {
            con_update_bell(g_con);
            needs_update = true;
        }
        if (needs_update && nanotime_ge(&now, &frame_deadline)) {
            // Try again on the next frame if this fails
            needs_update = (con_update_display(g_con) != 0);
            // The display mode may have changed
            con_get_frame_interval(g_con, &frame_interval);
            nanotime_add(&frame_deadline, &now, &frame_interval);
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
    tty_bounds_t scr;

    if (!tty_iscntl(TERM_FD)) {
        fail("stdin is not the controller end of a terminal");
    }


    // Take over the display. It is ours while we have the front buffer mapped. The
    // kernel frees our graphics resources when we terminate, no matter how
    g_con = con_create(TERM_FD, EMU_NAME);
    if (g_con == NULL) {
        fail("unable to initialize the display");
    }
    con_get_bounds(g_con, &scr);
    if (tty_setbounds(TERM_FD, &scr) != 0) {
        fail("unable to set the terminal size");
    }


    // Take over the keyboard. The last one who opens the HID manager gets the
    // events
    g_hid_fd = fs_open(NULL, "/dev/hid", O_RDONLY);
    if (g_hid_fd < 0) {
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
