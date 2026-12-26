// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "deadkey.h"
#include "keymap.h"

struct composition {
    char            base;
    unsigned char   composed;
};

struct accent {
    char32_t                            combining;
    char32_t                            spacing;        // The accent on its own
    const struct composition* _Nonnull  compositions;   // Ends with a 0 base
};


// Only the characters of the Latin-1 range because the font has no glyphs for others.

static const struct composition g_grave[] = {
    {'A', 0xc0}, {'E', 0xc8}, {'I', 0xcc}, {'O', 0xd2}, {'U', 0xd9},
    {'a', 0xe0}, {'e', 0xe8}, {'i', 0xec}, {'o', 0xf2}, {'u', 0xf9},
    {0, 0}
};

static const struct composition g_acute[] = {
    {'A', 0xc1}, {'E', 0xc9}, {'I', 0xcd}, {'O', 0xd3}, {'U', 0xda}, {'Y', 0xdd},
    {'a', 0xe1}, {'e', 0xe9}, {'i', 0xed}, {'o', 0xf3}, {'u', 0xfa}, {'y', 0xfd},
    {0, 0}
};

static const struct composition g_circumflex[] = {
    {'A', 0xc2}, {'E', 0xca}, {'I', 0xce}, {'O', 0xd4}, {'U', 0xdb},
    {'a', 0xe2}, {'e', 0xea}, {'i', 0xee}, {'o', 0xf4}, {'u', 0xfb},
    {0, 0}
};

static const struct composition g_tilde[] = {
    {'A', 0xc3}, {'N', 0xd1}, {'O', 0xd5},
    {'a', 0xe3}, {'n', 0xf1}, {'o', 0xf5},
    {0, 0}
};

static const struct composition g_diaeresis[] = {
    {'A', 0xc4}, {'E', 0xcb}, {'I', 0xcf}, {'O', 0xd6}, {'U', 0xdc},
    {'a', 0xe4}, {'e', 0xeb}, {'i', 0xef}, {'o', 0xf6}, {'u', 0xfc}, {'y', 0xff},
    {0, 0}
};

static const struct composition g_ring[] = {
    {'A', 0xc5}, {'a', 0xe5},
    {0, 0}
};

static const struct composition g_cedilla[] = {
    {'C', 0xc7}, {'c', 0xe7},
    {0, 0}
};

static const struct accent g_accents[] = {
    {0x0300, '`',  g_grave},
    {0x0301, 0xb4, g_acute},
    {0x0302, '^',  g_circumflex},
    {0x0303, '~',  g_tilde},
    {0x0308, 0xa8, g_diaeresis},
    {0x030a, 0xb0, g_ring},
    {0x0327, 0xb8, g_cedilla},
};
#define ACCENT_COUNT    (sizeof(g_accents) / sizeof(g_accents[0]))


static const struct accent* _Nullable find_accent(char32_t combining)
{
    for (size_t i = 0; i < ACCENT_COUNT; i++) {
        if (g_accents[i].combining == combining) {
            return &g_accents[i];
        }
    }

    return NULL;
}

// Returns the character that is the combination of 'accent' and 'base'; 0 if there is
// no such character.
static char32_t compose(const struct accent* _Nonnull accent, char32_t base)
{
    for (const struct composition* cp = accent->compositions; cp->base != 0; cp++) {
        if ((char32_t)cp->base == base) {
            return cp->composed;
        }
    }

    return 0;
}


void deadkey_init(struct deadkey* _Nonnull self)
{
    self->pending = 0;
}

size_t deadkey_map(struct deadkey* _Nonnull self, char32_t ch, bool is_repeat, char32_t* _Nonnull buf)
{
    // An accent that we don't know is not a dead key
    const struct accent* new_accent = find_accent(ch);

    // Holding a dead key down is the same as pressing it once
    if (new_accent && is_repeat) {
        return 0;
    }

    if (self->pending == 0) {
        if (new_accent) {
            self->pending = ch;
            return 0;
        }

        buf[0] = ch;
        return 1;
    }


    const struct accent* accent = find_accent(self->pending);
    const bool is_same = (self->pending == ch) ? true : false;

    self->pending = 0;

    if (is_same || ch == ' ') {
        buf[0] = accent->spacing;
        return 1;
    }

    if (new_accent) {
        self->pending = ch;
        buf[0] = accent->spacing;
        return 1;
    }

    if (ch == '\b') {
        return 0;
    }

    if (ch < 0x20 || ch == 0x7f || (ch >= KEY_CHAR_FUNCTION_FIRST && ch <= KEY_CHAR_FUNCTION_LAST)) {
        buf[0] = ch;
        return 1;
    }

    const char32_t composed = compose(accent, ch);
    if (composed) {
        buf[0] = composed;
        return 1;
    }

    buf[0] = accent->spacing;
    buf[1] = ch;
    return 2;
}
