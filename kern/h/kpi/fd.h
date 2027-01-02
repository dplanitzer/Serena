// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_FD_H
#define _KPI_FD_H 1

// Standard descriptors that are open when a process starts. These descriptors
// connect the process to the terminal input and output streams.
#define FD_STDIN    0
#define FD_STDOUT   1
#define FD_STDERR   2


// File (descriptor) flags (fd_flags_t)
#define O_RDONLY        0x0001
#define O_WRONLY        0x0002
#define O_RDWR          (O_RDONLY | O_WRONLY)
#define O_EXCL          0x0004
#define O_TRUNC         0x0008
#define O_APPEND        0x0010
#define O_NONBLOCK      0x0020
#define O_PERSISTEXEC   0x0040
// Opens a driver to get information about it. Can't be used to read or write data and
// can't be combined with O_RDONLY, O_WRONLY or O_TRUNC. See fs_open()
#define O_INFONLY       0x0080
#if defined(__KERNEL__)
#define O_EXONLY        0x10000
#define O_USERSPACE     0x20000
#endif

// File flags masks
#define O_ACCMASK   (O_RDONLY | O_WRONLY | O_RDWR)
#define O_MODMASK   (O_APPEND | O_NONBLOCK | O_PERSISTEXEC)
#if defined(__KERNEL__)
#define O_USERMASK  (O_ACCMASK | O_MODMASK | O_EXCL | O_TRUNC | O_INFONLY)
#endif


// fd_setflags() and tty_setflags() operation modes
#define _FD_FOP_NOP     0
#define FD_FOP_REPLACE  1
#define FD_FOP_ADD      2
#define FD_FOP_REMOVE   3


// File block preallocation flags
#define FD_ALLOC_CONTIGUOUS 1   /* All blocks with file data are next to each other on the disk */


// Descriptor types.
#define FD_TYPE_INVAL   -1
#define FD_TYPE_TTY      0
#define FD_TYPE_INO      1
#define FD_TYPE_DEV      2
#define FD_TYPE_FIFO     3
#define FD_TYPE_EVM      4


// Descriptor events. A program receives them through an event monitor. READABLE
// and WRITABLE are only reported if the program has asked for them. HANGUP and
// ERROR are always reported.
#define FD_EVT_READABLE 0x01    /* A read makes progress */
#define FD_EVT_WRITABLE 0x02    /* A write makes progress */
#define FD_EVT_HANGUP   0x04    /* Pipe: all write ends are closed. Terminal: the controller is gone */
#define FD_EVT_ERROR    0x08    /* The descriptor has failed. Pipe: all read ends are closed */

#endif /* _KPI_FD_H */
