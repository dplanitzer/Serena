// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef Console_h
#define Console_h

#include <stdbool.h>
#include <kern/errno.h>
#include <kpi/types.h>

//
// The kernel console. It prints the messages of the fatal error path and what
// systemd and consoled write to /dev/console because the regular console, which
// is implemented by consoled, doesn't work.
//
// It is output only and about as capable as a DEC VT05 without cursor addressing:
// - prints ASCII characters. Everything else shows up as a '?'
// - supports BS, HT, LF (includes a CR) and CR. Ignores all other control
//   characters. There are no escape sequences
// - wraps long lines and scrolls the screen
//
// The console has no state that must be set up. It works as soon as the graphics
// driver has set up the display.
//

// Prints the given characters. They are discarded while a process has mapped the
// front buffer since this means that the display belongs to this process. The
// console starts out with an empty screen if someone else has used the display
// since the last write.
extern void Console_Write(const char* _Nonnull buf, ssize_t nbytes);

// Prepares the console for printing a fatal error message in the top left corner
// of the screen, no matter who the display belongs to. Returns false if there is
// no display. Only meant to be used by the fatal error path with IRQs masked.
// Takes no locks.
extern bool Console_BeginPanic(void);

// Same as Console_Write() but takes no locks. Must only be called after
// Console_BeginPanic() has returned true.
extern void Console_PanicWrite(const char* _Nonnull buf, ssize_t nbytes);

#endif /* Console_h */
