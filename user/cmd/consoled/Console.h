// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Console_h
#define Console_h

#include <_cmndef.h>
#include <stdbool.h>
#include <stddef.h>
#include <kpi/terminal.h>


// The console implements support for the following standards:
// DEC VT52                                         <https://vt100.net/dec/ek-vt5x-op-001.pdf>
// DEC VT52 Atari Extensions                        <https://en.wikipedia.org/wiki/VT52#GEMDOS/TOS_extensions>
// DEC VT100                                        <https://vt100.net/docs/vt100-ug/contents.html>
// DEC VT102 (ANSI X3.41-1977 & ANSI X3.64-1979)    <https://vt100.net/docs/vt102-ug/contents.html>
//
struct Console;
typedef struct Console* ConsoleRef;


// Creates a new console that draws on the main display. Terminal reports are
// written to 'term_fd'. The display must not be in use by someone else. Returns
// NULL with errno set on failure.
extern ConsoleRef _Nullable Console_Create(int term_fd);
extern void Console_Destroy(ConsoleRef _Nullable self);

extern void Console_GetScreenSize(ConsoleRef _Nonnull self, tty_screen_t* _Nonnull scr);

// Writes the given UTF-8 encoded byte sequence of characters to the console.
extern void Console_Write(ConsoleRef _Nonnull self, const void* _Nonnull pBuffer, size_t nBytesToWrite);

// Returns true if the text cursor should blink. Console_BlinkTextCursor() should
// be called every blink interval in this case. Console_Write() turns the cursor
// on, so the blink interval starts over with every write.
extern bool Console_IsTextCursorBlinking(ConsoleRef _Nonnull self);
extern void Console_BlinkTextCursor(ConsoleRef _Nonnull self);

#endif /* Console_h */
