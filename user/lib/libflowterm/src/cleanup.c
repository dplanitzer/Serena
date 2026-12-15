//
//  cleanup.c
//  libflowterm
//
//  Created by Dietmar Planitzer on 8/22/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__flowterm.h"
#include <serena/fd.h>


void ft_cleanup(void)
{
    if (__ft_termin_fd >= 0) {
        fd_setflags(__ft_termin_fd, FD_FOP_REMOVE, O_NONBLOCK);
    }

    if (__ft_termout_do_esc) {
        // - turn mouse tracking off
        // - select the numeric keypad mode
        // - select replace mode and turn auto-wrap on
        // - turn cursor back on
        // - turn font styling off and reset colors to defaults
        ft_mousecntl(0);
        fputs("\033>\033[4l\033[?7h\033[?25h\033[0m", termout);
        fflush(termout);
    }
}
