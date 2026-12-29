// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <stdlib.h>
#include <string.h>

#define CAPS_VT52_ATARI (FT_CAP_CURSOR | FT_CAP_AUTOWRAP | FT_CAP_SAVE)

#define CAPS_VT100 (FT_CAP_STYLE | FT_CAP_COLOR | FT_CAP_CURSOR | FT_CAP_AUTOWRAP \
    | FT_CAP_SAVE | FT_CAP_INSERT_MODE | FT_CAP_KEYPAD | FT_CAP_MOUSE | FT_CAP_REPORT)


// Capabilities that need an input that is connected to the terminal
#define CAPS_INPUT (FT_CAP_KEYPAD | FT_CAP_MOUSE | FT_CAP_REPORT)


struct term_entry {
    const char* name;
    short       type;
    short       columns;
    short       rows;
    unsigned    caps;
};

// The Atari terminal is able to change colors but it has no way to go back to the
// default colors. So we don't use its colors.
static const struct term_entry g_term_table[] = {
    {"vt05",        _FT_TERM_VT05,  72, 20, 0},
    {"vt52",        _FT_TERM_VT52,  80, 24, FT_CAP_KEYPAD},
    {"vt52-atari",  _FT_TERM_VT52,  80, 25, CAPS_VT52_ATARI},
    {"vt100",       _FT_TERM_VT100, 80, 24, CAPS_VT100},
};
#define TERM_TABLE_COUNT    (sizeof(g_term_table) / sizeof(g_term_table[0]))


int ft_ctx_hascap(ft_ctx_t _Nonnull self, unsigned int caps)
{
    return (__ft_hascap(self, caps)) ? 1 : 0;
}

// Figures out what kind of terminal is connected to the output. Falls back to plain
// text output if the output is not connected to a terminal or if we don't know the
// terminal.
void __ft_config_term(ft_ctx_t _Nonnull self)
{
    const char* name = (__ft_isterm(self->out)) ? getenv("TERM") : NULL;

    self->type = _FT_TERM_NONE;
    self->caps = 0;
    self->columns = 40;
    self->rows = 25;

    if (name == NULL) {
        return;
    }

    for (size_t i = 0; i < TERM_TABLE_COUNT; i++) {
        const struct term_entry* ep = &g_term_table[i];

        if (!strcmp(ep->name, name)) {
            self->type = ep->type;
            self->caps = ep->caps;
            self->columns = ep->columns;
            self->rows = ep->rows;
            break;
        }
    }

    // The terminal would send its replies and events to whoever reads from it if we aren't
    // connected to its input. And we would wait for them in vain or swallow the input of the
    // application, e.g. if the input is a file
    if ((self->caps & CAPS_INPUT) != 0 && !__ft_isterm(self->in)) {
        self->caps &= ~CAPS_INPUT;
    }
}
