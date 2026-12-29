// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"


void ft_ctx_reset(ft_ctx_t _Nonnull self)
{
    __ft_reset_termin(self);

    if (self->type != _FT_TERM_NONE) {
        // - turn mouse tracking off
        // - select the numeric keypad mode
        // - select replace mode and turn auto-wrap on
        // - turn cursor back on
        // - turn font styling off and reset colors to defaults
        ft_ctx_mousecntl(self, 0);
        ft_ctx_keypadmode(self, FT_KEYPAD_NUMERIC);
        ft_ctx_insertmode(self, FT_OFF);
        ft_ctx_autowrap(self, FT_ON);
        ft_ctx_cursor(self, FT_ON);
        ft_ctx_resetstyle(self);
        fflush(self->out);
    }
}

void ft_cleanup(void)
{
    ft_reset();
}
