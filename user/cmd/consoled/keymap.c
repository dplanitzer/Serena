// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "keymap.h"
#include <stddef.h>


// Returns true if the given key map is valid and false otherwise.
bool keymap_is_valid(const struct keymap* _Nonnull map)
{
    const uint8_t* map_base = (const uint8_t*)map;

    if (map->type != KEY_MAP_TYPE_0
        || offsetof(struct keymap, range_offset) + map->range_count * sizeof(keymap_offset_t) > map->size) {
        return false;
    }

    for (uint16_t r = 0; r < map->range_count; r++) {
        if (map->range_offset[r] + sizeof(struct keymap_range) > map->size) {
            return false;
        }

        const struct keymap_range* range = (const struct keymap_range*)(map_base + map->range_offset[r]);

        if (range->type > KEY_MAP_RANGE_TYPE_2 || range->upper < range->lower) {
            return false;
        }

        // 4 characters per key
        const size_t traps_size = ((size_t)(range->upper - range->lower) + 1) * (4 << range->type);
        if (range->traps + traps_size > map->size) {
            return false;
        }
    }

    return true;
}

static char32_t keymap_range_map(const struct keymap_range* _Nonnull range, const uint8_t* _Nonnull map_base, const hid_evt_key_t* _Nonnull event)
{
    uint32_t evt_flags = event->flags;

    if ((evt_flags & HID_MODIFIER_CAPS_LOCK) && (event->keyCode >= KEY_A && event->keyCode <= KEY_Z)) {
        // Treat as shift for caps-able USB key code, except if the shift key is pressed at the same time
        if (!(evt_flags & HID_MODIFIER_SHIFT)) {
            evt_flags |= HID_MODIFIER_SHIFT;
        } else {
            evt_flags &= ~HID_MODIFIER_SHIFT;
        }
    }

    const void* traps = map_base + range->traps;
    const size_t base_idx = (size_t)(event->keyCode - range->lower) * 4;
    const size_t idx = base_idx + (evt_flags & (HID_MODIFIER_SHIFT|HID_MODIFIER_OPTION));
    char32_t ch;

    switch (range->type) {
        case KEY_MAP_RANGE_TYPE_0:
            ch = ((const uint8_t*)traps)[idx];
            if (ch == 0) {
                ch = ((const uint8_t*)traps)[base_idx];
            }
            break;

        case KEY_MAP_RANGE_TYPE_1:
            ch = ((const uint16_t*)traps)[idx];
            if (ch == 0) {
                ch = ((const uint16_t*)traps)[base_idx];
            }
            break;

        case KEY_MAP_RANGE_TYPE_2:
            ch = ((const uint32_t*)traps)[idx];
            if (ch == 0) {
                ch = ((const uint32_t*)traps)[base_idx];
            }
            break;

        default:
            ch = 0;
            break;
    }

    if (ch == 0) {
        return KEYMAP_NO_CHAR;
    }
    if ((evt_flags & HID_MODIFIER_CONTROL) && ch < 0x80) {
        ch &= 0x1f;     // drop bits 7, 6 and 5
    }

    return ch;
}


// Maps the given up/down key event to a Unicode character. Returns KEYMAP_NO_CHAR if
// the key press or release should be ignored.
char32_t keymap_map(const struct keymap* _Nonnull map, const hid_evt_key_t* _Nonnull event)
{
    const uint8_t* map_base = (const uint8_t*)map;
    const hid_key_t key_code = event->keyCode;

    for (int i = 0; i < map->range_count; i++) {
        const struct keymap_range* range = (const struct keymap_range*)(map_base + map->range_offset[i]);

        if (key_code >= range->lower && key_code <= range->upper) {
            return keymap_range_map(range, map_base, event);
        }
    }

    return KEYMAP_NO_CHAR;
}
