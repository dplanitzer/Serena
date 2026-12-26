// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef deadkey_h
#define deadkey_h

#include <stdbool.h>
#include <stddef.h>
#include <uchar.h>

// A dead key is a key that a key map maps to a Unicode combining character, e.g.
// U+0301 (combining acute accent). It doesn't generate a character right away. It
// changes the next character instead:
// *) a letter: generates the letter with the accent, e.g. e acute
// *) space or the same dead key again: generates the accent on its own
// *) another dead key: generates the accent on its own. The other dead key is now
//    waiting for the next character
// *) backspace: takes the dead key back
// *) any other control character or function key: drops the dead key
// *) anything else: generates the accent on its own, followed by the character

// Maximum number of characters that deadkey_map() returns
#define DEADKEY_MAX_CHARS   2

struct deadkey {
    char32_t    pending;    // Combining character that waits for the next character; 0 if none
};


extern void deadkey_init(struct deadkey* _Nonnull self);

// Processes the next character 'ch' that keymap_map() has returned. 'is_repeat' tells
// whether it comes from an auto-repeated key. Stores the characters that should be sent
// to the terminal in 'buf' and returns how many there are. This may be 0.
extern size_t deadkey_map(struct deadkey* _Nonnull self, char32_t ch, bool is_repeat, char32_t* _Nonnull buf);

#endif /* deadkey_h */
