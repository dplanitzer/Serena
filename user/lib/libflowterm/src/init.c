// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

char __ft_outbuf[_FT_OUTBUF_SIZE];
char __ft_outbuf_alt[_FT_OUTBUF_SIZE];


int ft_init(unsigned int flags)
{
    __ft_init_events();

    ft_settermin(stdin);
    ft_settermout(stdout);
    
    ft_insertmode(FT_OFF);
    
    return 0;
}
