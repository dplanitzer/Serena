// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"


void ft_ctx_keypadmode(ft_ctx_t _Nonnull self, int mode)
{
    const char* esc_seq;

    if (!__ft_hascap(self, FT_CAP_KEYPAD)) {
        return;
    }


    switch (mode) {
        case FT_KEYPAD_NUMERIC:
            esc_seq = "\033>";
            break;

        case FT_KEYPAD_APP_MODE:
            esc_seq = "\033=";
            break;

        default:
            errno = EINVAL;
            return;
    }

    fputs(esc_seq, self->out);
    fflush(self->out);
}
