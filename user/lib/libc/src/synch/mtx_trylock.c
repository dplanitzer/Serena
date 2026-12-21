// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__synch.h"

int mtx_trylock(mtx_t* _Nonnull self)
{
    int s = _MTX_AVAILABLE;
    atomic_int_compare_exchange_strong(&self->state, &s, _MTX_LOCKED);
    
    return (s == _MTX_AVAILABLE) ? 0 : EBUSY;
}
