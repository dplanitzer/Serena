// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_TTY_H
#define _KPI_TTY_H 1

#include <kpi/fd.h>
#include <kpi/fs_perms.h>
#include <kpi/ioctl.h>

//
// Terminals (/tty)
//
// The tty_create() system call creates a new terminal and returns its controller
// end. Read from it to get the output of the applications and write key presses to
// it. The application end of the terminal is /tty/<number>. The terminal goes away
// when the last descriptor for its controller end is closed.
//
// The application end belongs to the user who has created the terminal and has the
// permissions that were passed to tty_create() from the moment that it exists. Note
// that the permissions are only checked when the terminal is opened.
//

// Recommended permissions for the application end of a terminal: only the owner (and
// root) may read the input and write output.
#define TTY_DFLT_PERMS  (FS_USR_R | FS_USR_W)

typedef struct tty_bounds {
    int columns;
    int rows;
} tty_bounds_t;

// Returns the current screen bounds of the terminal.
// tty_bounds(tty_bounds_t* _Nonnull info)
#define IOCMD_TTY_BOUNDS \
IOCMD_MAKE(IOPROTO_TTY, 1, _IOCMD_ACC_RDWR, 0)

// Returns the foreground process group of the terminal and 0 if there is none.
// tty_foreground(void) -> pgrp
#define IOCMD_TTY_FOREGROUND \
IOCMD_MAKE(IOPROTO_TTY, 2, _IOCMD_ACC_RDWR, 0)

// Sets the foreground process group of the terminal. The group must belong to
// the session of the caller. 0 means that there is no foreground process group.
// Hot keys like Ctrl-C send a process event to the foreground process group. They are
// ordinary input if there is no foreground process group. See tty_hotkey_t. All other
// process groups are in the background. See TTY_BKG_READ and TTY_BKG_WRITE.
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


// Hot key actions
#define TTY_ACTION_NONE         0   // The byte is ordinary input
#define TTY_ACTION_INTERRUPT    1   // Ctrl-C: sends PROC_EVT_INTERRUPT to the foreground process group. Discards all pending input and output
#define TTY_ACTION_QUIT         2   // Ctrl-\: sends PROC_EVT_QUIT to the foreground process group. Discards all pending input and output
#define TTY_ACTION_SUSPEND      3   // Ctrl-Z: sends PROC_EVT_SUSPEND to the foreground process group. Discards nothing
#define TTY_ACTION_EOF          4   // Ctrl-D: read() returns the input that comes before it and the next read() returns 0
#define TTY_ACTION_XOFF         5   // Ctrl-S: pauses the output
#define TTY_ACTION_XON          6   // Ctrl-Q: resumes the output

// Number of hot keys. There is one hot key per action, not counting TTY_ACTION_NONE
#define TTY_HOTKEY_COUNT        6

// A hot key is a byte that triggers an action when the controller writes it to the
// terminal. The settings belong to the terminal and not to the process that has
// changed them.
//
// Hot keys are ordinary input if there is no foreground process group or if they are
// turned off (see TTY_HOTKEYS). There is one exception: the XON hot key always resumes paused output.
// The INTERRUPT and QUIT hot keys resume it too. The controller receives a CAN
// character in place of the output that they discard.
typedef struct tty_hotkey {
    unsigned char   byte;       // Must be a control character (0x01 - 0x1F, 0x7F), except escape (0x1B)
    unsigned char   action;     // TTY_ACTION_XXX
} tty_hotkey_t;

// Changes the hot keys that are listed in 'keys' and leaves all others alone. The
// entries are applied in order. An action has at most one hot key and a byte triggers
// at most one action. Thus assigning an action to a byte removes the previous hot key
// of the action and the previous action of the byte. TTY_ACTION_NONE removes the hot
// key 'byte'. An entry { 0, TTY_ACTION_NONE } is ignored. Fails with EINVAL and
// changes nothing if one of the entries is not valid. Removing the XON hot key
// resumes paused output.
// tty_sethotkeys(const tty_hotkey_t* _Nonnull keys, size_t nkeys)
#define IOCMD_TTY_SET_HOTKEYS \
IOCMD_MAKE(IOPROTO_TTY, 9, _IOCMD_ACC_RDWR, 0)

// Returns the hot keys. 'nkeys' is the number of entries that fit in 'keys'. Always
// returns TTY_HOTKEY_COUNT entries. The entry of an action that has no hot key is
// { 0, TTY_ACTION_NONE }. Fails with ERANGE if the buffer is too small.
// tty_hotkeys(tty_hotkey_t* _Nonnull keys, size_t nkeys)
#define IOCMD_TTY_GET_HOTKEYS \
IOCMD_MAKE(IOPROTO_TTY, 10, _IOCMD_ACC_RDWR, 0)


// Terminal flags. They belong to the terminal and not to the process that has changed
// them.
//
// TTY_HOTKEYS: the hot keys are active. All bytes are ordinary input otherwise. The
// assignments of the hot keys don't change. Turning the hot keys off resumes paused
// output.
//
// TTY_BKG_READ: a process that isn't in the foreground process group never receives
// input. Its process group receives a PROC_EVT_BKG_READ when it tries to read, which
// suspends the group unless it has registered the event. The read then waits until the
// group is in the foreground, or fails with EAGAIN if the descriptor is in O_NONBLOCK
// mode. The event is sent again if there is new input and the group is still in the
// background.
//
// TTY_BKG_WRITE: same for a write and PROC_EVT_BKG_WRITE. A write that has already
// started is always completed.
//
// The last two flags have no effect while there is no foreground process group.
typedef int tty_flags_t;

#define TTY_HOTKEYS     0x01
#define TTY_BKG_READ    0x02
#define TTY_BKG_WRITE   0x04

// All flags that can be changed
#define TTY_MODMASK     (TTY_HOTKEYS | TTY_BKG_READ | TTY_BKG_WRITE)

// The flags of a new terminal
#define TTY_DFLT_FLAGS  (TTY_HOTKEYS | TTY_BKG_READ)

// Atomically updates the terminal flags and returns the old ones. 'op' is one of the
// FD_FOP_XXX operations. Flags that are not in TTY_MODMASK are ignored.
// tty_setflags(int op, tty_flags_t flags) -> old flags
#define IOCMD_TTY_SETFLAGS \
IOCMD_MAKE(IOPROTO_TTY, 11, _IOCMD_ACC_RDWR, 0)


// Controller end: returns the number of the terminal.
// __tty_number(void) -> number
#define IOCMD_TTY_NUMBER \
IOCMD_MAKE(IOPROTO_TTY, 4, _IOCMD_ACC_RD, 0)

// Controller end: reads the output of the applications. Same as a read() but
// waits until the absolute time 'deadline' (CLOCK_MONOTONIC) at most. Fails with
// ETIMEDOUT if no output has arrived by then and with EAGAIN if no output is
// available and 'deadline' is 0.
// __tty_read_output(const nanotime_t* _Nonnull deadline, void* _Nonnull buf, size_t nbytes) -> number of bytes read
#define IOCMD_TTY_READ_OUTPUT \
IOCMD_MAKE(IOPROTO_TTY, 5, _IOCMD_ACC_RD, 0)

// Controller end: sets the screen size that IOCMD_TTY_BOUNDS returns.
// tty_setbounds(const tty_bounds_t* _Nonnull info)
#define IOCMD_TTY_SET_BOUNDS \
IOCMD_MAKE(IOPROTO_TTY, 6, _IOCMD_ACC_WR, 0)

#endif /* _KPI_TTY_H */
