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
// group. They are ordinary input if there is no foreground process group.
// @Concurrency: Safe
extern int tty_setforeground(int fd, pid_t pgrp);


// Hot keys: control characters that trigger an action instead of being delivered to
// the application as input. A new terminal has these hot keys:
// Ctrl-C   TTY_ACTION_INTERRUPT    sends PROC_EVT_INTERRUPT to the foreground process group
// Ctrl-\   TTY_ACTION_QUIT         sends PROC_EVT_QUIT to the foreground process group
// Ctrl-Z   TTY_ACTION_STOP         sends PROC_EVT_STOP to the foreground process group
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

// Application end: turns all hot keys off if 'flag' is 0 and on otherwise. All bytes are
// delivered to the application while the hot keys are off. This doesn't change which
// key triggers which action. Turning the hot keys off resumes paused output.
// @Concurrency: Safe
extern int tty_enablehotkeys(int fd, int flag);

// Application end: returns 1 if the hot keys are enabled, 0 if they are disabled and -1
// with errno set on an error.
// @Concurrency: Safe
extern int tty_hotkeysenabled(int fd);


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
