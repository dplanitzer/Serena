// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Terminal_h
#define Terminal_h

#include <stdbool.h>
#include <evm/EventSource.h>
#include <ext/nanotime.h>
#include <kern/errno.h>
#include <kobj/Object.h>
#include <kpi/tty.h>
#include <kpi/types.h>


// A terminal connects applications with the program that implements the terminal
// user interface (the controller. E.g. consoled):
//
//  controller -> WriteInput()  -> [hot keys] -> input buffer  -> Read()  -> app
//  controller <- ReadOutput()  <-               output buffer <- Write() <- app
//
// The kernel doesn't interpret the bytes that go through a terminal with one
// exception: hot keys (see Terminal_WriteInput()). There is no line editing and
// no echo.
//
// A terminal exists until its controller goes away. At this point the terminal
// is hung up: applications can still read the pending input and receive an EOF
// after that. Writes fail with EIO.
final_class(Terminal, Object);


extern errno_t Terminal_Create(int num, TerminalRef _Nullable * _Nonnull pOutSelf);

// Returns the number that identifies the terminal.
extern int Terminal_GetNumber(TerminalRef _Nonnull self);

// Hangs up the terminal. Wakes everyone who is waiting for the terminal.
extern void Terminal_Hangup(TerminalRef _Nonnull self);
extern bool Terminal_IsHungUp(TerminalRef _Nonnull self);

extern void Terminal_GetScreenSize(TerminalRef _Nonnull self, tty_bounds_t* _Nonnull scr);
extern errno_t Terminal_SetScreenSize(TerminalRef _Nonnull self, const tty_bounds_t* _Nonnull scr);


// The two ends of a terminal
enum {
    kTerminalEnd_Application,
    kTerminalEnd_Controller
};

// Prepares the registration of an event monitor for the given end of the terminal
// and returns the event source that has to be observed. A terminal doesn't support
// thresholds. FD_EVT_WRITABLE isn't supported by the controller end because writing
// input never blocks. Returns EINVAL in both cases.
extern errno_t Terminal_GetEventSource(TerminalRef _Nonnull self, int end, evm_change_t* _Nonnull chg, EventSource* _Nullable * _Nonnull pOutSource);

// Checks whether an end of the terminal is ready with respect to 'reg'. The number
// of readable bytes doesn't go past an EOF hot key. So FD_EVT_READABLE with a count
// of 0 means that the next read returns an EOF. The controller end is readable if
// there is output and if it isn't paused. The application end reports FD_EVT_HANGUP
// once the terminal is hung up.
extern bool Terminal_QueryEvents(TerminalRef _Nonnull self, int end, const EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt);


//
// Application end
//

// Reads up to 'nBytesToRead' bytes of input. Blocks while no input is available
// and returns as soon as some is available. Returns 0 bytes if the user has pressed
// the EOF hot key.
//
// 'pgrp' is the process group of the caller. It receives a PROC_EVT_BKG_READ and no input
// if it is in the background and if TTY_BKG_READ is set.
extern errno_t Terminal_Read(TerminalRef _Nonnull self, void* _Nonnull buf, ssize_t nBytesToRead, bool allowBlocking, pid_t pgrp, ssize_t* _Nonnull nOutBytesRead);

// Writes 'nBytesToWrite' bytes of output. Blocks while the output buffer is
// full. The data of a write is never mixed with the data of other writes. This
// makes sure that an escape sequence stays intact.
//
// 'pgrp' is the process group of the caller. It receives a PROC_EVT_BKG_WRITE and nothing
// is written while it is in the background and if TTY_BKG_WRITE is set.
extern errno_t Terminal_Write(TerminalRef _Nonnull self, const void* _Nonnull buf, ssize_t nBytesToWrite, bool allowBlocking, pid_t pgrp, ssize_t* _Nonnull nOutBytesWritten);

// Waits until the controller has read all output that is pending right now. Output
// that is written after this call doesn't extend the wait. Discarded output counts
// as read. Returns EIO if the terminal is hung up before all output has been read.
extern errno_t Terminal_Drain(TerminalRef _Nonnull self);

// Discards the pending input and/or output. 'mask' is a combination of
// TTY_DISCARD_XXX values.
extern errno_t Terminal_Discard(TerminalRef _Nonnull self, int mask);

// Returns the foreground process group and 0 if there is none.
extern pid_t Terminal_GetForegroundGroup(TerminalRef _Nonnull self);

// Makes 'pgrp' the foreground process group. The group must belong to the
// session 'sid'. There is no foreground process group if 'pgrp' is 0.
extern errno_t Terminal_SetForegroundGroup(TerminalRef _Nonnull self, pid_t pgrp, pid_t sid);

// Get/set the hot keys and the flags. See the IOCMD_TTY_XXX commands.
extern errno_t Terminal_GetHotKeys(TerminalRef _Nonnull self, tty_hotkey_t* _Nonnull keys, size_t nkeys);
extern errno_t Terminal_SetHotKeys(TerminalRef _Nonnull self, const tty_hotkey_t* _Nonnull keys, size_t nkeys);
extern errno_t Terminal_SetFlags(TerminalRef _Nonnull self, int op, tty_flags_t flags, tty_flags_t* _Nonnull pOldFlags);


//
// Controller end
//

// Reads up to 'nBytesToRead' bytes of output. Blocks while no output is
// available and until the absolute time 'deadline' has been reached at most.
// Returns EAGAIN if no output is available and 'deadline' is 0 and ETIMEDOUT if
// the deadline has been reached. Paused output counts as not available.
extern errno_t Terminal_ReadOutput(TerminalRef _Nonnull self, void* _Nonnull buf, ssize_t nBytesToRead, const nanotime_t* _Nonnull deadline, ssize_t* _Nonnull nOutBytesRead);

// Writes input (key presses, terminal reports). Never blocks: input that doesn't
// fit in the input buffer is dropped. This way a hot key always gets through,
// even if the application doesn't read its input.
//
// Executes the hot keys that are part of the input. See tty_hotkey_t.
extern void Terminal_WriteInput(TerminalRef _Nonnull self, const void* _Nonnull buf, ssize_t nBytesToWrite);

#endif /* Terminal_h */
