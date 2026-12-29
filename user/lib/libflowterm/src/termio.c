// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <serena/fd.h>

FILE* _Nonnull  termin;
FILE* _Nonnull  termout;

static struct ft_input  g_default_input;

// Not connected to a terminal until ft_init() is called
struct ft_ctx   __ft_default_ctx = {.in_fd = -1, .type = _FT_TERM_NONE, .columns = 40, .rows = 25};


int ft_settermin(FILE* _Nonnull stream)
{
    ft_ctx_t self = FT_DEFAULT_CTX;
    const int fd = fileno(stream);

    if (fd < 0) {
        errno = EINVAL;
        return -1;
    }

    if (self->input == NULL) {
        // The event nodes must be added to the cache only once
        __ft_init_input(&g_default_input);
        self->input = &g_default_input;
    }

    termin = stream;
    __ft_set_termin(self, stream, fd);
    __ft_config_term(self);
    
    return 0;
}

int ft_settermout(FILE* _Nonnull stream)
{
    termout = stream;
    FT_DEFAULT_CTX->out = stream;
    __ft_config_term(FT_DEFAULT_CTX);

    return 0;
}

void __ft_set_termin(ft_ctx_t _Nonnull self, FILE* _Nonnull stream, int fd)
{
    self->in = stream;
    self->in_fd = fd;
    setvbuf(stream, NULL, _IONBF, 0);
}
