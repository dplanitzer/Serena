// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"

int ft_init(unsigned int flags)
{
    ft_settermin(stdin);
    ft_settermout(stdout);
    
    ft_insertmode(FT_OFF);
    
    return 0;
}
