// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef emu_h
#define emu_h

#include <_cmndef.h>
#include <stdbool.h>
#include <stdint.h>

struct con;
struct emu;


// A terminal emulator interprets the output stream of the application and turns
// it into calls to the con_xxx() functions. The console knows nothing about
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

    // Returns true if the emulator is not inside of an escape sequence and it
    // would print upcoming printable ASCII characters and execute upcoming
    // LF, CR and HT characters with con_linefeed(), a move to column 0 and
    // con_tab(). The console combines upcoming scrolls only if this is the case.
    // HT may work differently if auto-wrap is off, since the column doesn't matter
    // then.
    bool                    (*is_plain_text)(const struct emu* _Nonnull ep);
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

#endif /* emu_h */
