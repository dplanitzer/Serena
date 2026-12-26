// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef _LOG_H
#define _LOG_H

#include <stdarg.h>
#include <stdbool.h>
#include <kpi/types.h>


// Initialize the log package. It's save to call this before kalloc is initialized.
// All log messages go to the log ring buffer, which can be read through
// /dev/klog. systemd, consoled and login write their error messages to /dev/klog
// too. The oldest messages are dropped if the ring buffer is full.
extern void log_init(void);

// Enables the log lock. The log package doesn't lock before this function has
// been called, because its lock needs a current vcpu. Call this once from the
// boot vcpu before IRQs are enabled and before any other vcpu may run.
extern void log_start_locking(void);

// Switches the log package to panic mode. Only meant to be called by the fatal
// error path with IRQs masked. Takes no locks. All further output goes to the
// kernel console if there is a display and true is returned. Otherwise the log
// ring buffer is cleared, all further output goes to the ring buffer and false is
// returned. The output is then available as a NUL terminated string at
// log_buffer(). Calling this function again has no effect and returns the same
// value.
extern bool log_panic(void);

// Prints a message in panic mode. Takes no locks. Must only be called after
// log_panic().
extern void log_panic_vprintf(const char* _Nonnull format, va_list ap);
extern void log_panic_printf(const char* _Nonnull format, ...);

// Writes the given byte sequence to the log buffer
extern void log_write(const char* _Nonnull buf, ssize_t nbytes);

// Reads 'nbytes' from the log buffer and writes the bytes to 'buf'. Returns the
// number of bytes actually read. This number will be 0 if the log buffer is
// empty.
extern ssize_t log_read(void* _Nonnull buf, ssize_t nbytes);

// Copies the newest messages in the log buffer to 'buf' as a NUL terminated
// string. 'bufSize' must be > 0. Starts with a complete line if there are more
// messages than what fits in 'buf'. Does not remove anything from the log buffer.
extern void log_copy_tail(char* _Nonnull buf, size_t bufSize);

// Returns a pointer to the log buffer.
extern const char* _Nonnull log_buffer(void);


extern void printf(const char* _Nonnull format, ...);
extern void vprintf(const char* _Nonnull format, va_list ap);

#endif /* _LOG_H */
