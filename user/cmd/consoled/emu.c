// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "console_priv.h"
#include "keymap.h"
#include <string.h>


static const struct emu_ops* const g_emu_table[] = {
    &emu_vt05_ops,
    &emu_vt52_ops,
    &emu_vt52_atari_ops,
    &emu_vt100_ops,
    NULL
};


const struct emu_ops* _Nullable emu_lookup(const char* _Nonnull name)
{
    for (const struct emu_ops* const* p = g_emu_table; *p; p++) {
        if (!strcmp((*p)->name, name)) {
            return *p;
        }
    }

    return NULL;
}


size_t emu_key_seq(char* _Nonnull buf, const char* _Nonnull seq)
{
    const size_t len = strlen(seq);

    memcpy(buf, seq, len);
    return len;
}

size_t emu_key_char(char* _Nonnull buf, char32_t ch)
{
    if (ch < 0x80) {
        *buf = (char)ch;
        return 1;
    }

    switch (ch) {
        case KEY_CHAR_KEYPAD_00:        return emu_key_seq(buf, "00");
        case KEY_CHAR_KEYPAD_000:       return emu_key_seq(buf, "000");
        case KEY_CHAR_KEYPAD_AND_AND:   return emu_key_seq(buf, "&&");
        case KEY_CHAR_KEYPAD_OR_OR:     return emu_key_seq(buf, "||");
        default:                        break;
    }

    if (ch >= KEY_CHAR_FUNCTION_FIRST && ch <= KEY_CHAR_FUNCTION_LAST) {
        return 0;
    }

    mbstate_t mbs;
    memset(&mbs, 0, sizeof(mbs));
    const size_t len = c32rtomb(buf, ch, &mbs);
    return (len != (size_t)-1) ? len : 0;
}

char emu_app_keypad_char(const struct emu* _Nonnull ep, char32_t ch, uint32_t flags)
{
    if (!ep->cp->flags.is_app_keypad || (flags & (HID_MODIFIER_KEY_PAD|HID_MODIFIER_CONTROL)) != HID_MODIFIER_KEY_PAD) {
        return 0;
    }

    if (ch >= '0' && ch <= '9') {
        return 'p' + (ch - '0');
    }

    switch (ch) {
        case '.':   return 'n';
        case '\n':  return 'M';
        default:    return 0;
    }
}
