// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _SERENA_TTY_H
#define _SERENA_TTY_H 1

#include <kpi/nanotime.h>
#include <kpi/tty.h>
#include <serena/types.h>

__CPP_BEGIN

// A terminal has two ends: applications use the application end to read their
// input and to write their output. The controller end is used by whoever displays
// the terminal: it reads the output of the applications and writes key presses.


// Creates a new terminal and returns a descriptor for its controller end. 'buf'
// receives the path of the application end ("/tty/<number>"). 'bufsiz' is the size
// of the buffer in bytes, including the trailing '\0'. The terminal goes away when
// the last descriptor for its controller end is closed. Returns -1 and sets errno
// on an error. Fails with ERANGE if the buffer is too small. The buffer holds an
// empty string in this case, provided that it isn't empty itself.
//
// The application end belongs to the user and group of the calling process and has the
// access permissions 'perms' from the moment that it exists. Use TTY_DFLT_PERMS unless
// there is a good reason not to: only the owner (and root) may open the terminal. The
// umask of the process is ignored. Fails with EBUSY if there are too many terminals and
// with ENOENT if the terminal catalog isn't mounted.
// @Concurrency: Safe
extern int tty_create(char* _Nonnull buf, size_t bufsiz, fs_perms_t perms);

// Returns 1 if 'fd' refers to the controller end of a terminal. Otherwise returns 0
// and sets errno.
// @Concurrency: Safe
extern int tty_iscntl(int fd);


// Returns the current screen size of the terminal. Works with both ends.
// @Concurrency: Safe
extern int tty_bounds(int fd, tty_bounds_t* _Nonnull bounds);

// Controller end: sets the screen size that tty_bounds() returns. Fails with
// EINVAL if the size isn't valid.
// @Concurrency: Safe
extern int tty_setbounds(int fd, const tty_bounds_t* _Nonnull bounds);


// Application end: returns the foreground process group of the terminal and 0 if
// there is none. Returns -1 and sets errno appropriately on an error.
// @Concurrency: Safe
extern pid_t tty_foreground(int fd);

// Application end: sets the foreground process group of the terminal. The group
// must belong to the session of the caller. 0 means that there is no foreground
// process group. Hot keys like Ctrl-C send a process event to the foreground process
// group. They are ordinary input if there is no foreground process group. A process in a
// different group is in the background. See TTY_BKG_READ and TTY_BKG_WRITE below.
// @Concurrency: Safe
extern int tty_setforeground(int fd, pid_t pgrp);


// Hot keys: control characters that trigger an action instead of being delivered to
// the application as input. A new terminal has these hot keys:
// Ctrl-C   TTY_ACTION_INTERRUPT    sends PROC_EVT_INTERRUPT to the foreground process group
// Ctrl-\   TTY_ACTION_QUIT         sends PROC_EVT_QUIT to the foreground process group
// Ctrl-Z   TTY_ACTION_SUSPEND      sends PROC_EVT_SUSPEND to the foreground process group
// Ctrl-D   TTY_ACTION_EOF          a read() returns 0 (end of file)
// Ctrl-S   TTY_ACTION_XOFF         pauses the output
// Ctrl-Q   TTY_ACTION_XON          resumes the output
//
// INTERRUPT and QUIT also discard all pending input and output. Hot keys are ordinary
// input if there is no foreground process group, except that XON always resumes paused
// output. The settings belong to the terminal and stay in effect after the application
// has exited. An application that changes them should restore them before it exits.

// Application end: changes the hot keys listed in 'keys' and leaves all others alone.
// The entries are applied in order. An action has at most one hot key and a byte
// triggers at most one action. E.g. { 0x0b, TTY_ACTION_INTERRUPT } makes Ctrl-K the
// interrupt key and Ctrl-C ordinary input. { 0x03, TTY_ACTION_NONE } removes the hot
// key Ctrl-C. An entry { 0, TTY_ACTION_NONE } is ignored. Returns 0 on success and -1
// with errno set on an error. Fails with EINVAL and changes nothing if an action is not
// valid or if a byte is not a control character or is the escape character.
// @Concurrency: Safe
extern int tty_sethotkeys(int fd, const tty_hotkey_t* _Nonnull keys, size_t nkeys);

// Application end: returns the current hot keys. 'nkeys' is the number of entries that
// fit in the buffer 'keys'. Always stores TTY_HOTKEY_COUNT entries. The entry of an
// action that has no hot key is { 0, TTY_ACTION_NONE }. Returns 0 on success and -1 with
// errno set on an error. Fails with ERANGE if the buffer is too small.
// @Concurrency: Safe
extern int tty_hotkeys(int fd, tty_hotkey_t* _Nonnull keys, size_t nkeys);


// Terminal flags:
// TTY_HOTKEYS      the hot keys are active. All bytes are delivered to the application
//                  otherwise. This doesn't change which key triggers which action.
//                  Turning the hot keys off resumes paused output
// TTY_BKG_READ     a process in the background that tries to read is suspended by a
//                  PROC_EVT_BKG_READ. It never receives input that is meant for the
//                  foreground process group
// TTY_BKG_WRITE    same for a process that tries to write and PROC_EVT_BKG_WRITE. The
//                  output of background processes is displayed right away otherwise
//
// A new terminal has the flags TTY_DFLT_FLAGS: everything except TTY_BKG_WRITE. The events
// are sent to the process group of the reader or writer. If it has registered the event,
// then a fd_read() or fd_write() waits until the group is in the foreground. It fails with
// EAGAIN if the descriptor is in O_NONBLOCK mode. The flags belong to the terminal and stay
// in effect after the application has exited. An application that changes them should
// restore them before it exits.

// Application end: returns the current terminal flags. Returns -1 and sets errno on an
// error.
// @Concurrency: Safe
extern tty_flags_t tty_flags(int fd);

// Application end: atomically updates the terminal flags by combining the current flags
// with 'flags' based on the combination operation 'op': FD_FOP_ADD, FD_FOP_REMOVE or
// FD_FOP_REPLACE. Flags that are not in TTY_MODMASK are silently ignored. Returns the old
// flags on success and -1 with errno set on an error. Pass the old flags with
// FD_FOP_REPLACE to restore them.
// @Concurrency: Safe
extern tty_flags_t tty_setflags(int fd, int op, tty_flags_t flags);


// Application end: waits until the controller has read all output that was pending
// in the terminal at the time of the call. Discarded output counts as read. Waits
// even if 'fd' is in O_NONBLOCK mode. Requires write access. Note that this function
// doesn't know about data that is still in a stdio buffer: call fflush() first.
// Returns 0 on success and -1 with errno set on an error. Fails with EIO if the
// terminal goes away before all output has been read.
// @Concurrency: Safe
extern int tty_drain(int fd);

// Application end: throws away the data that is pending in the terminal. 'mask'
// selects what should be discarded:
// TTY_DISCARD_INPUT    input that nobody has read yet. Requires read access
// TTY_DISCARD_OUTPUT   output that the controller hasn't read yet. Requires write
//                      access. The controller receives a CAN character in place of
//                      the output since an escape sequence may have been cut in half
// Data in stdio buffers is not affected. Returns 0 on success and -1 with errno set
// on an error. Fails with EINVAL if the mask isn't valid and EBADF if 'fd' doesn't
// have the required access. Nothing is discarded in this case.
// @Concurrency: Safe
extern int tty_discard(int fd, int mask);


// Controller end: reads up to 'nbytes' bytes of the output of the applications.
// Same as fd_read() but waits until the absolute time 'deadline' (CLOCK_MONOTONIC)
// at most. Returns the number of bytes read. Returns -1 and sets errno on an error.
// Fails with ETIMEDOUT if no output has arrived by the deadline and with EAGAIN if
// no output is available and 'deadline' is 0.
// @Concurrency: Safe
extern ssize_t tty_read_output(int fd, const nanotime_t* _Nonnull deadline, void* _Nonnull buf, size_t nbytes);

__CPP_END

#endif /* _SERENA_TTY_H */
