// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef emu_h
#define emu_h

#include <_cmndef.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <uchar.h>

struct con;
struct emu;


// A terminal emulator interprets the output stream of the application and turns
// it into calls to the con_xxx() functions. It also turns key presses into the byte
// sequences that the terminal sends to the application. The console knows nothing about
// escape sequences. An emulator lives in its own emu_xxx.c file and keeps its
// parser and all other state that is specific to it private.
//
// To add an emulator: write the emu_xxx.c file, declare its emu_ops below and add
// it to the table in emu.c.
struct emu_ops {
    const char* _Nonnull    name;

    // Allocates a new emulator that draws on the console 'cp'. Returns NULL with
    // errno set on failure.
    struct emu* _Nullable   (*create)(struct con* _Nonnull cp);
    void                    (*destroy)(struct emu* _Nonnull ep);

    // Invoked every time the console switches to this emulator. The emulator
    // should put its parser into the initial state and it must select a font.
    void                    (*activate)(struct emu* _Nonnull ep);

    // Processes a code point of the output stream. The console has already
    // decoded the UTF-8 encoding.
    void                    (*put_char)(struct emu* _Nonnull ep, uint32_t ch);

    // Prints a run of 'nchars' printable ASCII characters (0x20 - 0x7E). This is the
    // same as calling put_char() for every one of them, but a lot faster. The console
    // only calls this if is_plain_text() returns true. 'chars' is the next part of
    // the output stream. See con_print_text().
    void                    (*put_text)(struct emu* _Nonnull ep, const unsigned char* _Nonnull chars, size_t nchars);

    // Returns true if the emulator is not inside of an escape sequence and it
    // would print upcoming printable ASCII characters and execute upcoming
    // LF, CR and HT characters with con_linefeed(), a move to column 0 and
    // con_tab(). The console combines upcoming scrolls only if this is the case.
    // HT may work differently if auto-wrap is off, since the column doesn't matter
    // then.
    bool                    (*is_plain_text)(const struct emu* _Nonnull ep);

    // Converts the character 'ch' of a key press into the byte sequence that the
    // terminal sends for it. 'ch' is a Unicode character or one of the KEY_CHAR_XXX
    // function key characters. 'flags' are the HID_MODIFIER_XXX flags of the event.
    // Returns the length of the sequence; 0 if the terminal has no such key.
    //
    // 'buf' is CON_MAX_KEY_SEQ_LENGTH (16) bytes big. No sequence may be longer than
    // that. This is not checked.
    //
    // NOTE: runs on the input vcpu while the other functions run on the main vcpu.
    // So this function must not change any state and it should only read state that
    // fits into a single word.
    size_t                  (*map_key)(const struct emu* _Nonnull ep, char32_t ch, uint32_t flags, char* _Nonnull buf);
};


// The common part of all emulators. Must be the first field of an emulator.
struct emu {
    const struct emu_ops* _Nonnull  ops;
    struct con* _Nonnull            cp;
    struct emu* _Nullable           next;   // Owned by the console
};


extern const struct emu_ops emu_vt05_ops;
extern const struct emu_ops emu_vt52_ops;
extern const struct emu_ops emu_vt52_atari_ops;
extern const struct emu_ops emu_vt100_ops;


// Returns the emulator with the given name; NULL if it doesn't exist.
extern const struct emu_ops* _Nullable emu_lookup(const char* _Nonnull name);


// Helpers for the map_key() function of an emulator:

// Copies the escape sequence 'seq' to 'buf' and returns its length.
extern size_t emu_key_seq(char* _Nonnull buf, const char* _Nonnull seq);

// Copies the UTF-8 encoding of 'ch' to 'buf' and returns its length. Returns 0 if 'ch'
// is a function key. The exceptions are the KEY_CHAR_KEYPAD_XXX keys, which generate
// the text that is printed on the key. This is the default for all keys for which the
// terminal has no special sequence.
extern size_t emu_key_char(char* _Nonnull buf, char32_t ch);

// Returns the last character of the sequence that a VT52 and VT100 send for a digit,
// period or enter key on the keypad if the alternate/application keypad mode is on.
// Returns 0 if the mode is off or this is a different key.
extern char emu_app_keypad_char(const struct emu* _Nonnull ep, char32_t ch, uint32_t flags);

#endif /* emu_h */
