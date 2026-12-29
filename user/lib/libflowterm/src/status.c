// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"


int ft_ctx_status(ft_ctx_t _Nonnull self)
{
    if (__ft_hascap(self, FT_CAP_REPORT)) {
        ft_event_t evt;

        fputs("\033[5n", self->out);
        fflush(self->out);
    
        // ft_getevent() returns a FT_EVT_EOF event if the input has reached EOF
        if (ft_ctx_getevent(self, _FT_MSK_STATUS, 0, &evt) == 0 && evt.type == _FT_EVT_STATUS) {
            return evt.data.report.param[0];
        }
    }
    else {
        errno = ENOTSUP;
    }

    return -1;
}
