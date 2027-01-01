// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef console_h
#define console_h

#include <_cmndef.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <uchar.h>
#include <ext/nanotime.h>
#include <serena/tty.h>


// The console implements support for the following standards:
// DEC VT05                                         <https://vt100.net/docs/vt05-rm/contents.html>
// DEC VT52                                         <https://vt100.net/dec/ek-vt5x-op-001.pdf>
// DEC VT52 Atari Extensions                        <https://en.wikipedia.org/wiki/VT52#GEMDOS/TOS_extensions>
// DEC VT100                                        <https://vt100.net/docs/vt100-ug/contents.html>
// DEC VT102 (ANSI X3.41-1977 & ANSI X3.64-1979)    <https://vt100.net/docs/vt102-ug/contents.html>
//
struct con;


// Creates a new console that draws on the main display. Terminal reports are
// written to 'term_fd'. The console starts with the terminal emulator 'emu_name':
// "vt05", "vt52", "vt52-atari" or "vt100". The display must not be in use by
// someone else. Returns NULL with errno set on failure; EINVAL means that the
// emulator doesn't exist.
extern struct con* _Nullable con_create(int term_fd, const char* _Nonnull emu_name);
extern void con_destroy(struct con* _Nullable cp);

extern void con_get_bounds(struct con* _Nonnull cp, tty_bounds_t* _Nonnull scr);

// Writes the given UTF-8 encoded byte sequence of characters to the console. The text
// appears right away. Everything else (colors, text cursor, bell) appears with the next
// con_update_display().
extern void con_write(struct con* _Nonnull cp, const void* _Nonnull buf, size_t nbytes);

// Longest byte sequence that a key press generates. This is enough for the longest
// UTF-8 sequence and for the longest escape sequence of all terminal emulators.
#define CON_MAX_KEY_SEQ_LENGTH  16

// Converts the character 'ch' of a key press into the byte sequence that the current
// terminal emulator sends for it. 'ch' is what deadkey_map() has returned and 'flags'
// are the modifier flags of the key event. 'buf' must be CON_MAX_KEY_SEQ_LENGTH bytes
// big. Returns the length of the sequence; 0 if there's nothing to send. This function
// and con_is_auto_repeat() are the only ones that may be called while another vcpu is
// executing con_write().
extern size_t con_map_key(struct con* _Nonnull cp, char32_t ch, uint32_t flags, char* _Nonnull buf);

// Returns true if automatically repeated key presses should be sent.
extern bool con_is_auto_repeat(struct con* _Nonnull cp);

// Returns true if the text cursor should blink. con_blink_cursor() should
// be called every blink interval in this case. con_write() turns the cursor
// on, so the blink interval starts over with every write.
extern bool con_is_cursor_blinking(struct con* _Nonnull cp);
extern void con_blink_cursor(struct con* _Nonnull cp);

// Returns true and the time at which the current flash of the visual bell ends, if the
// bell is ringing. con_update_bell() should be called at this time.
extern bool con_get_bell_deadline(struct con* _Nonnull cp, nanotime_t* _Nonnull deadline);

// Ends the flash of the visual bell if it is time to do so.
extern void con_update_bell(struct con* _Nonnull cp);

// Updates the colors and the text cursor on the screen. This should be called once per
// frame if something has changed. Does nothing if the screen is up to date. Waits if the
// display can't keep up. Returns 0 on success and -1 with errno set on failure.
extern int con_update_display(struct con* _Nonnull cp);

// Returns the duration of a frame.
extern void con_get_frame_interval(struct con* _Nonnull cp, nanotime_t* _Nonnull interval);

#endif /* console_h */
