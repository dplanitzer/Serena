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
// @Concurrency: Safe
extern int tty_create(char* _Nonnull buf, size_t bufsiz);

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
// there is none.
// @Concurrency: Safe
extern int tty_foreground(int fd, pid_t* _Nonnull pgrp);

// Application end: sets the foreground process group of the terminal. The group
// must belong to the session of the caller. 0 means that there is no foreground
// process group. Pressing Ctrl-C sends SIG_INTERRUPT to the foreground process
// group. It also discards all pending input and output. Ctrl-C is an ordinary
// character if there is no foreground process group.
// @Concurrency: Safe
extern int tty_setforeground(int fd, pid_t pgrp);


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
