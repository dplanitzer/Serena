// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "keymap.h"
#include <string.h>


// Returns true if the given key map is valid and false otherwise.
// XXX Should check that all offsets are inside the map->size range.
bool keymap_is_valid(const struct keymap* _Nonnull map)
{
    const uint8_t* map_base = (const uint8_t*) map;

    for (uint16_t r = 0; r < map->range_count; r++) {
        const struct keymap_range* range = (const struct keymap_range*)(map_base + map->range_offset[r]);
        const uint16_t key_count = range->upper - range->lower;

        switch (range->type) {
            case KEY_MAP_RANGE_TYPE_3: {
                const uint16_t* traps = (const uint16_t*)(map_base + range->traps);

                for (uint16_t k = 0; k <= key_count; k++) {
                    // XXX This should really only check at most KEYMAP_MAX_SEQ_LENGTH+1 bytes
                    if (strlen((const char*)(map_base + traps[k])) > KEYMAP_MAX_SEQ_LENGTH) {
                        return false;
                    }
                }
            } break;

            default:
                break;
        }
    }
    return true;
}



static ssize_t keymap_range_map_type0(const struct keymap_range* _Nonnull range, const uint8_t* _Nonnull map_base, const hid_evt_key_t* _Nonnull event, char* _Nonnull out_chars)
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

    const uint32_t* traps = (const uint32_t*)(map_base + range->traps);
    const char* trap = (const char*) &traps[event->keyCode - range->lower];
    const unsigned int modifier_idx = evt_flags & (HID_MODIFIER_SHIFT|HID_MODIFIER_OPTION);
    char ch = trap[modifier_idx];

    if (ch == '\0') {
        ch = trap[0];
    }
    if (evt_flags & HID_MODIFIER_CONTROL) {
        ch &= 0x1f;     // drop bits 7, 6 and 5
    }

    *out_chars = ch;

    return 1;
}

// Maps a USB key code to a nul-terminated UTF8 string. Ignores modifier keys.
static ssize_t keymap_range_map_type3(const struct keymap_range* _Nonnull range, const uint8_t* _Nonnull map_base, const hid_evt_key_t* _Nonnull event, char* _Nonnull out_chars, ssize_t max_chars)
{
    const uint16_t* trap_offsets = (const uint16_t*)(map_base + range->traps);
    const int key_idx = event->keyCode - range->lower;
    const uint16_t trap_offset = trap_offsets[key_idx];
    const char* trap_string = (const char*)(map_base + trap_offset);
    ssize_t i = 0;
    
    while (*trap_string != '\0' && i < max_chars) {
        *out_chars++ = *trap_string++;
        i++;
    }

    return i;
}


// Maps the given up/down key event to a sequence of bytes. Usually that
// sequence is only a single byte long. However it may be multiple bytes
// long or of length 0. The length of the sequence the event was mapped to is
// returned. If that length is zero then the key press or release should be
// ignored. Note that this function returns a sequence of bytes and not a
// C string. Consequently the sequence is not nul-terminated.
ssize_t keymap_map(const struct keymap* _Nonnull map, const hid_evt_key_t* _Nonnull event, void* _Nonnull buf, ssize_t max_bytes)
{
    if (max_bytes > 0) {
        const uint8_t* map_base = (const uint8_t*)map;
        const hid_key_t key_code = event->keyCode;

        for (int i = 0; i < map->range_count; i++) {
            const struct keymap_range* range = (const struct keymap_range*)(map_base + map->range_offset[i]);

            if (key_code >= range->lower && key_code <= range->upper) {
                switch (range->type) {
                    case KEY_MAP_RANGE_TYPE_0:
                        return keymap_range_map_type0(range, map_base, event, buf);

                    case KEY_MAP_RANGE_TYPE_3:
                        return keymap_range_map_type3(range, map_base, event, buf, max_bytes);

                    default:
                        return 0;
                }
            }
        }
    }

    return 0;
}
