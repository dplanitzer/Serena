//
//  curpos.c
//  libflowterm
//
//  Created by Dietmar Planitzer on 8/30/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__flowterm.h"


void ft_curpos(int* _Nonnull x, int* _Nonnull y)
{
    ft_event_t evt;

    if (!__ft_termout_do_esc) {
        *x = 1;
        *y = 1;
        return;
    }

    
    fputs("\033[6n", termout);
    fflush(termout);
    
    // ft_getevent() returns a FT_EVT_EOF event if the input has reached EOF
    if (ft_getevent(_FT_MSK_CURSOR_POSITION, 0, &evt) == 0
        && evt.type == _FT_EVT_CURSOR_POSITION
        && evt.data.report.param[0] > 0 && evt.data.report.param[1] > 0) {
        *x = evt.data.report.param[1];
        *y = evt.data.report.param[0];
    }
    else {
        *x = 1;
        *y = 1;
    }
}
