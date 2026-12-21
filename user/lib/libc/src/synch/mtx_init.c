// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__synch.h"

int mtx_init(mtx_t* _Nonnull self, int type)
{
    switch (type) {
        case mtx_plain:
        case mtx_timed:
            break;

        default:
            return EINVAL;
    }

    atomic_init(&self->state, 0);
    self->caps = type;
    
    return 0;
}
