// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_CONSOLE_H
#define _KPI_CONSOLE_H 1

#include <kpi/ioctl.h>


typedef struct con_screen {
    int columns;
    int rows;
} con_screen_t;

// Returns the current screen size of the console.
// con_get_screen(con_screen_t* _Nonnull info)
#define IOCMD_TTY_SCREEN \
IOCMD_MAKE(IOPROTO_TTY, 1, _IOCMD_ACC_RDWR, 0)


typedef struct con_cursor {
    int x, y;   // one based
} con_cursor_t;

// Returns the current cursor position.
// con_get_cursor(con_cursor_t* _Nonnull info)
#define IOCMD_TTY_CURSOR \
IOCMD_MAKE(IOPROTO_TTY, 2, _IOCMD_ACC_RDWR, 0)

// Takes the display away from the kernel console so that the caller can use it.
// The kernel console discards its output until the descriptor on which this
// command was issued is closed. It then takes the display back with the next
// write and starts out with an empty screen. Fails with EBUSY if someone else has
// already taken the display. Only supported by /dev/console.
// take_display(void)
#define IOCMD_TTY_TAKE_DISPLAY \
IOCMD_MAKE(IOPROTO_TTY, 8, _IOCMD_ACC_WR, 0)


//
// Terminals (/term)
//
// Opening /term/new with O_RDWR creates a new terminal and returns its
// controller end. Read from it to get the output of the applications and write
// key presses to it. The application end of the terminal is /term/<number>. The
// terminal goes away when the last descriptor for its controller end is closed.
//

// Returns the foreground process group of the terminal and 0 if there is none.
// term_get_foreground(pid_t* _Nonnull pgrp)
#define IOCMD_TTY_FOREGROUND \
IOCMD_MAKE(IOPROTO_TTY, 3, _IOCMD_ACC_RDWR, 0)

// Sets the foreground process group of the terminal. The group must belong to
// the session of the caller. 0 means that there is no foreground process group.
// Pressing Ctrl-C sends SIG_INTERRUPT to the foreground process group. It also
// discards all pending input and output. The controller receives a CAN character
// in place of the discarded output. Ctrl-C is an ordinary character if there is no
// foreground process group.
// term_set_foreground(pid_t pgrp)
#define IOCMD_TTY_SET_FOREGROUND \
IOCMD_MAKE(IOPROTO_TTY, 4, _IOCMD_ACC_RDWR, 0)


// Controller end: returns the number of the terminal.
// term_get_number(int* _Nonnull num)
#define IOCMD_TTY_NUMBER \
IOCMD_MAKE(IOPROTO_TTY, 5, _IOCMD_ACC_RD, 0)

// Controller end: reads the output of the applications. Same as a read() but
// waits until the absolute time 'deadline' (CLOCK_MONOTONIC) at most. Fails with
// ETIMEDOUT if no output has arrived by then and with EAGAIN if no output is
// available and 'deadline' is 0.
// term_read_output(const nanotime_t* _Nonnull deadline, void* _Nonnull buf, size_t nbytes, ssize_t* _Nonnull nBytesRead)
#define IOCMD_TTY_READ_OUTPUT \
IOCMD_MAKE(IOPROTO_TTY, 6, _IOCMD_ACC_RD, 0)

// Controller end: sets the screen size that IOCMD_TTY_SCREEN returns.
// term_set_screen(const con_screen_t* _Nonnull info)
#define IOCMD_TTY_SET_SCREEN \
IOCMD_MAKE(IOPROTO_TTY, 7, _IOCMD_ACC_WR, 0)

#endif /* _KPI_CONSOLE_H */
