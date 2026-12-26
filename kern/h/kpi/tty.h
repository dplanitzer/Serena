// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_TTY_H
#define _KPI_TTY_H 1

#include <kpi/ioctl.h>

//
// Terminals (/tty)
//
// Opening /tty/new with O_RDWR creates a new terminal and returns its
// controller end. Read from it to get the output of the applications and write
// key presses to it. The application end of the terminal is /tty/<number>. The
// terminal goes away when the last descriptor for its controller end is closed.
// Opening /tty/new without O_RDWR fails with EINVAL.
//

typedef struct tty_bounds {
    int columns;
    int rows;
} tty_bounds_t;

// Returns the current screen bounds of the terminal.
// tty_bounds(tty_bounds_t* _Nonnull info)
#define IOCMD_TTY_BOUNDS \
IOCMD_MAKE(IOPROTO_TTY, 1, _IOCMD_ACC_RDWR, 0)

// Returns the foreground process group of the terminal and 0 if there is none.
// tty_foreground(pid_t* _Nonnull pgrp)
#define IOCMD_TTY_FOREGROUND \
IOCMD_MAKE(IOPROTO_TTY, 2, _IOCMD_ACC_RDWR, 0)

// Sets the foreground process group of the terminal. The group must belong to
// the session of the caller. 0 means that there is no foreground process group.
// Pressing Ctrl-C sends SIG_INTERRUPT to the foreground process group. It also
// discards all pending input and output. The controller receives a CAN character
// in place of the discarded output. Ctrl-C is an ordinary character if there is no
// foreground process group.
// tty_setforeground(pid_t pgrp)
#define IOCMD_TTY_SET_FOREGROUND \
IOCMD_MAKE(IOPROTO_TTY, 3, _IOCMD_ACC_RDWR, 0)

// Waits until the controller has read all output that was pending at the time of
// the call. Ignores O_NONBLOCK. Discarded output counts as read. Fails with EIO if
// the terminal is hung up before all output has been read.
// tty_drain(void)
#define IOCMD_TTY_DRAIN \
IOCMD_MAKE(IOPROTO_TTY, 7, _IOCMD_ACC_WR, 0)


// IOCMD_TTY_DISCARD mask
#define TTY_DISCARD_INPUT   1
#define TTY_DISCARD_OUTPUT  2

// Discards the pending input and/or output. 'mask' is a combination of
// TTY_DISCARD_XXX values. Fails with EINVAL if it is 0 or contains unknown bits.
// Discarding input requires read access and discarding output requires write
// access. The controller receives a CAN character in place of the discarded output.
// tty_discard(int mask)
#define IOCMD_TTY_DISCARD \
IOCMD_MAKE(IOPROTO_TTY, 8, _IOCMD_ACC_RDWR, 0)


// Controller end: returns the number of the terminal.
// __tty_number(int* _Nonnull num)
#define IOCMD_TTY_NUMBER \
IOCMD_MAKE(IOPROTO_TTY, 4, _IOCMD_ACC_RD, 0)

// Controller end: reads the output of the applications. Same as a read() but
// waits until the absolute time 'deadline' (CLOCK_MONOTONIC) at most. Fails with
// ETIMEDOUT if no output has arrived by then and with EAGAIN if no output is
// available and 'deadline' is 0.
// __tty_read_output(const nanotime_t* _Nonnull deadline, void* _Nonnull buf, size_t nbytes, ssize_t* _Nonnull nBytesRead)
#define IOCMD_TTY_READ_OUTPUT \
IOCMD_MAKE(IOPROTO_TTY, 5, _IOCMD_ACC_RD, 0)

// Controller end: sets the screen size that IOCMD_TTY_BOUNDS returns.
// tty_setbounds(const tty_bounds_t* _Nonnull info)
#define IOCMD_TTY_SET_BOUNDS \
IOCMD_MAKE(IOPROTO_TTY, 6, _IOCMD_ACC_WR, 0)

#endif /* _KPI_TTY_H */
