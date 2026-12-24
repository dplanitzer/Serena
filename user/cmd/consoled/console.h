// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef console_h
#define console_h

#include <_cmndef.h>
#include <stdbool.h>
#include <stddef.h>
#include <serena/tty.h>


// The console implements support for the following standards:
// DEC VT52                                         <https://vt100.net/dec/ek-vt5x-op-001.pdf>
// DEC VT52 Atari Extensions                        <https://en.wikipedia.org/wiki/VT52#GEMDOS/TOS_extensions>
// DEC VT100                                        <https://vt100.net/docs/vt100-ug/contents.html>
// DEC VT102 (ANSI X3.41-1977 & ANSI X3.64-1979)    <https://vt100.net/docs/vt102-ug/contents.html>
//
struct con;


// Creates a new console that draws on the main display. Terminal reports are
// written to 'term_fd'. The display must not be in use by someone else. Returns
// NULL with errno set on failure.
extern struct con* _Nullable con_create(int term_fd);
extern void con_destroy(struct con* _Nullable cp);

extern void con_get_bounds(struct con* _Nonnull cp, tty_bounds_t* _Nonnull scr);

// Writes the given UTF-8 encoded byte sequence of characters to the console.
extern void con_write(struct con* _Nonnull cp, const void* _Nonnull buf, size_t nbytes);

// Returns true if the text cursor should blink. con_blink_cursor() should
// be called every blink interval in this case. con_write() turns the cursor
// on, so the blink interval starts over with every write.
extern bool con_is_cursor_blinking(struct con* _Nonnull cp);
extern void con_blink_cursor(struct con* _Nonnull cp);

#endif /* console_h */
