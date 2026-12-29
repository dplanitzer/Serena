// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"


unsigned int ft_ctx_mousecntl(ft_ctx_t _Nonnull self, unsigned int mask)
{
    const unsigned int old_mask = self->mouse_cntl;
    const char* esc_seq;

    if (!__ft_hascap(self, FT_CAP_MOUSE)) {
        return old_mask;
    }


    if ((mask & FT_ENABLED) == FT_ENABLED) {
        if ((mask & FT_MOTION) == FT_MOTION) {
            esc_seq = "\033[?1000h\033[?1003h\033[?1006h";
        }
        else {
            // Turn motion tracking off in case it was on before
            esc_seq = "\033[?1003l\033[?1000h\033[?1006h";
        }
    }
    else {
        esc_seq = "\033[?1003l\033[?1000l\033[?1006l";
    }

    fputs(esc_seq, self->out);
    fflush(self->out);

    self->mouse_cntl = mask & (FT_ENABLED | FT_MOTION);
    return old_mask;
}
