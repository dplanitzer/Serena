// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <serena/tty.h>


void ft_ctx_screensize(ft_ctx_t _Nonnull self, int* _Nonnull width, int* _Nonnull height)
{
    tty_bounds_t scr;
    ft_event_t evt;

    // Ask the terminal driver first. It answers right away and this works with
    // terminals that aren't able to report the cursor position.
    const int saved_err = errno;
    if (tty_bounds(fileno(self->out), &scr) == 0 && scr.columns > 0 && scr.rows > 0) {
        *width = scr.columns;
        *height = scr.rows;
        return;
    }
    errno = saved_err;


    *width = self->columns;
    *height = self->rows;

    if (!__ft_hascap(self, FT_CAP_REPORT)) {
        return;
    }


    // The driver doesn't know the size, e.g. because this is a serial terminal.
    // Ask the terminal itself.
    // Save cursor; move it to impossible location (will get clipped); query cursor position; restore cursor
    fputs("\0337\033[9999;9999f\033[6n\0338", self->out);
    fflush(self->out);
    
    // ft_getevent() returns a FT_EVT_EOF event if the input has reached EOF
    if (ft_ctx_getevent(self, _FT_MSK_CURSOR_POSITION, 0, &evt) == 0
        && evt.type == _FT_EVT_CURSOR_POSITION
        && evt.data.report.param[0] > 0 && evt.data.report.param[1] > 0) {
        *width = evt.data.report.param[1];
        *height = evt.data.report.param[0];
    }
}
