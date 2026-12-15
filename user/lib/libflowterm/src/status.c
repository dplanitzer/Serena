//
//  status.c
//  libflowterm
//
//  Created by Dietmar Planitzer on 8/31/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__flowterm.h"


int ft_status(void)
{
    if (__ft_termout_do_esc) {
        ft_event_t evt;

        fputs("\033[5n", termout);
        fflush(termout);
    
        // ft_getevent() returns a FT_EVT_EOF event if the input has reached EOF
        if (ft_getevent(_FT_MSK_STATUS, 0, &evt) == 0 && evt.type == _FT_EVT_STATUS) {
            return evt.data.report.param[0];
        }
    }

    return -1;
}
