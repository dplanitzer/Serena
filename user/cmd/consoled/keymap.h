// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef keymap_h
#define keymap_h

#include <stdbool.h>
#include <stdint.h>
#include <uchar.h>
#include <kpi/hid_event.h>
#include <kpi/hid_keys.h>

// A key map maps a USB key code to a Unicode character. The mapping can take the
// current state of the modifier flags into account. Function keys map to characters
// in the Unicode private use area (see KEY_CHAR_XXX below). It is up to the receiver
// of the character to turn it into something else, like an escape sequence.
//
// A key map consists of a table of 'key mapping ranges'. Each key mapping range
// starts at a certain USB key code and covers all USB key codes up to an upper
// boundary key code. Each key code range consists of a table of 'key code traps'.
//
// There are different types of key code traps. They all map a USB key code to a
// single character depending on the current state of the modifier flags. They differ
// in the number of bits per character.
//
// Each key code trap has an associated action. Currently the only supported
// action is the default action which is 'marking'.
//
// The key code trap actions are:
// *) Marking: the associated character is returned
// *) Combining: the associated character is added to a buffer. This action
//               continues until the user presses a key that is associated with
//               a marking character. The marking character is still appended to
//               the buffer and the buffer is drained and its contents returned.
//
// The combining action gives the same functionality that dead keys gave in the
// traditional model except that they make it easier to define dead keys since
// dead keys naturally map to decomposed Unicode character strings.


// A positive byte offset to the desired data. The offset is relative to the
// first byte of the keymap data structure.
typedef uint16_t    keymap_offset_t;


// 'traps' points to an array of 4 characters per key:
// *) character #0: unmodified, #1: shift, #2: option, #3: shift + option
// *) control key clears bits 7, 6 & 5 and is applied after applying the shift
//    and alt keys to select the character. Characters outside of the ASCII range
//    ignore the control key
// *) left and right hand modifier keys produce the same character
// *) a \0 character in one of the shifted positions produces the base character
// *) a \0 character in the base position means that the key produces nothing
// *) all keys are marking
#define KEY_MAP_RANGE_TYPE_0    0       // ASCII: 8 bits per character
#define KEY_MAP_RANGE_TYPE_1    1       // UTF-16: 16 bits per character. No surrogate pairs
#define KEY_MAP_RANGE_TYPE_2    2       // UTF-32: 32 bits per character

struct keymap_range {
    uint16_t        type;
    hid_key_t      lower;
    hid_key_t      upper;
    keymap_offset_t traps;
};


// Big endian
#define KEY_MAP_TYPE_0  0

struct keymap {
    uint16_t        type;
    uint16_t        size;   // Overall size of key map in bytes
    uint16_t        range_count;
    keymap_offset_t range_offset[1];
};


// Unicode private use characters for function keys. They have the same values as in
// OpenStep/macOS and as the FT_CHAR_XXX characters in flowterm.h.
#define KEY_CHAR_CURSOR_UP      0xf700
#define KEY_CHAR_CURSOR_DOWN    0xf701
#define KEY_CHAR_CURSOR_LEFT    0xf702
#define KEY_CHAR_CURSOR_RIGHT   0xf703
#define KEY_CHAR_F1             0xf704
#define KEY_CHAR_F2             0xf705
#define KEY_CHAR_F3             0xf706
#define KEY_CHAR_F4             0xf707
#define KEY_CHAR_F5             0xf708
#define KEY_CHAR_F6             0xf709
#define KEY_CHAR_F7             0xf70a
#define KEY_CHAR_F8             0xf70b
#define KEY_CHAR_F9             0xf70c
#define KEY_CHAR_F10            0xf70d
#define KEY_CHAR_F11            0xf70e
#define KEY_CHAR_F12            0xf70f
#define KEY_CHAR_F13            0xf710
#define KEY_CHAR_F14            0xf711
#define KEY_CHAR_F15            0xf712
#define KEY_CHAR_F16            0xf713
#define KEY_CHAR_F17            0xf714
#define KEY_CHAR_F18            0xf715
#define KEY_CHAR_F19            0xf716
#define KEY_CHAR_F20            0xf717
#define KEY_CHAR_F21            0xf718
#define KEY_CHAR_F22            0xf719
#define KEY_CHAR_F23            0xf71a
#define KEY_CHAR_F24            0xf71b
#define KEY_CHAR_INSERT         0xf727
#define KEY_CHAR_DELETE         0xf728  // Delete Forward
#define KEY_CHAR_HOME           0xf729
#define KEY_CHAR_BEGIN          0xf72a
#define KEY_CHAR_END            0xf72b
#define KEY_CHAR_PAGE_UP        0xf72c
#define KEY_CHAR_PAGE_DOWN      0xf72d
#define KEY_CHAR_PRINT_SCREEN   0xf72e
#define KEY_CHAR_SCROLL_LOCK    0xf72f
#define KEY_CHAR_PAUSE          0xf730
#define KEY_CHAR_SYS_REQ        0xf731
#define KEY_CHAR_STOP           0xf734
#define KEY_CHAR_MENU           0xf735
#define KEY_CHAR_SELECT         0xf741
#define KEY_CHAR_EXECUTE        0xf742
#define KEY_CHAR_UNDO           0xf743
#define KEY_CHAR_FIND           0xf745
#define KEY_CHAR_HELP           0xf746

// Range of all function key characters
#define KEY_CHAR_FUNCTION_FIRST 0xf700
#define KEY_CHAR_FUNCTION_LAST  0xf8ff

// Specific to Serena: keypad keys that stand for more than one character. Note that
// 0xf750 - 0xf763 are the FT_CHAR_KEYPAD_XXX characters. A key map doesn't use those.
// An ordinary keypad key produces an ordinary character and the event has the
// HID_MODIFIER_KEY_PAD flag set.
#define KEY_CHAR_KEYPAD_00      0xf764  // 00
#define KEY_CHAR_KEYPAD_000     0xf765  // 000
#define KEY_CHAR_KEYPAD_AND_AND 0xf766  // &&
#define KEY_CHAR_KEYPAD_OR_OR   0xf767  // ||


// The key doesn't produce a character. This is not 0 because Ctrl-Space and Ctrl-@
// produce the character U+0000.
#define KEYMAP_NO_CHAR  ((char32_t)0xffffffff)


// Returns true if the given key map is valid and false otherwise.
extern bool keymap_is_valid(const struct keymap* _Nonnull map);

// Maps the given up/down key event to a Unicode character. Returns KEYMAP_NO_CHAR if
// the key press or release should be ignored.
extern char32_t keymap_map(const struct keymap* _Nonnull map, const hid_evt_key_t* _Nonnull event);

#endif /* keymap_h */
