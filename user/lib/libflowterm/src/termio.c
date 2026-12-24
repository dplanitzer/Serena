// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <serena/fd.h>

FILE* _Nonnull  termin;
FILE* _Nonnull  termout;

int     __ft_termin_fd = -1;    // >= 0 if valid; -1 if not valid


int ft_settermin(FILE* _Nonnull stream)
{
    const int fd = fileno(stream);

    if (fd < 0) {
        errno = EINVAL;
        return -1;
    }


    __ft_termin_fd = fd;
    termin = stream;
    setvbuf(termin, NULL, _IONBF, 0);
    
    return 0;
}

int ft_settermout(FILE* _Nonnull stream)
{
    termout = stream;
    __ft_config_term();

    return 0;
}
