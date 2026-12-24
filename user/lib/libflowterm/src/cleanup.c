// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <serena/fd.h>


void ft_cleanup(void)
{
    if (__ft_termin_fd >= 0) {
        fd_setflags(__ft_termin_fd, FD_FOP_REMOVE, O_NONBLOCK);
    }

    if (__ft_term_type != _FT_TERM_NONE) {
        // - turn mouse tracking off
        // - select the numeric keypad mode
        // - select replace mode and turn auto-wrap on
        // - turn cursor back on
        // - turn font styling off and reset colors to defaults
        ft_mousecntl(0);
        ft_keypadmode(FT_KEYPAD_NUMERIC);
        ft_insertmode(FT_OFF);
        ft_autowrap(FT_ON);
        ft_cursor(FT_ON);
        ft_resetstyle();
        fflush(termout);
    }
}
