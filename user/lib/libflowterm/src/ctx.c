// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <stdlib.h>

// A context that is able to receive events
struct ft_inout_ctx {
    struct ft_ctx   ctx;
    struct ft_input input;
};


ft_ctx_t _Nullable ft_ctx_create(FILE* _Nullable infile, FILE* _Nonnull outfile)
{
    const int in_fd = (infile) ? fileno(infile) : -1;

    if (infile && in_fd < 0) {
        errno = EINVAL;
        return NULL;
    }

    ft_ctx_t self = calloc(1, (infile) ? sizeof(struct ft_inout_ctx) : sizeof(struct ft_ctx));
    if (self == NULL) {
        return NULL;
    }

    self->in_fd = -1;
    self->out = outfile;
    if (infile) {
        self->input = &((struct ft_inout_ctx*)self)->input;
        __ft_init_input(self->input);
        __ft_set_termin(self, infile, in_fd);
    }
    __ft_config_term(self);

    return self;
}

void ft_ctx_destroy(ft_ctx_t _Nullable self)
{
    if (self) {
        // Undo what ft_ctx_getevent() has done to the descriptor. Don't send anything to
        // the terminal because another context may be using it
        if (self->in_fd >= 0) {
            __ft_config_termin(self, 0);
        }
        free(self);
    }
}

FILE* _Nonnull ft_ctx_out(ft_ctx_t _Nonnull self)
{
    return self->out;
}
