// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"


int ft_ctx_curpos(ft_ctx_t _Nonnull self, int* _Nonnull x, int* _Nonnull y)
{
    ft_event_t evt;

    *x = 1;
    *y = 1;

    if (!__ft_hascap(self, FT_CAP_REPORT)) {
        errno = ENOTSUP;
        return -1;
    }

    
    fputs("\033[6n", self->out);
    fflush(self->out);
    
    // ft_getevent() returns a FT_EVT_EOF event if the input has reached EOF
    if (ft_ctx_getevent(self, _FT_MSK_CURSOR_POSITION, 0, &evt) == 0
        && evt.type == _FT_EVT_CURSOR_POSITION
        && evt.data.report.param[0] > 0 && evt.data.report.param[1] > 0) {
        *x = evt.data.report.param[1];
        *y = evt.data.report.param[0];
        return 0;
    }

    return -1;
}
