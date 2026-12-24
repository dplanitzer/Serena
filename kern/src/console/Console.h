// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef Console_h
#define Console_h

#include <stdbool.h>
#include <kpi/types.h>

//
// The kernel console. It prints the messages of the fatal error path. Nothing
// else uses it: printf() writes to the kernel log and applications use the
// terminals of the /term catalog, which consoled displays.
//
// It is about as capable as a DEC VT05 without cursor addressing:
// - prints ASCII characters. Everything else shows up as a '?'
// - supports BS, HT, LF (includes a CR) and CR. Ignores all other control
//   characters. There are no escape sequences
// - wraps long lines and scrolls the screen
//
// These functions take no locks. They must only be called by the fatal error path
// with IRQs masked.
//

// Takes over the display, no matter who it belongs to, and moves the cursor to the
// top left corner of the screen. The lines that are not printed on keep their
// content. Returns false if there is no display.
extern bool Console_Open(void);

// Prints the given characters. Must only be called after Console_Open() has
// returned true.
extern void Console_Write(const char* _Nonnull buf, ssize_t nbytes);

#endif /* Console_h */
