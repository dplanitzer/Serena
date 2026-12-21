// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__synch.h"

int cnd_init(cnd_t* _Nonnull self)
{
    atomic_init(&self->seq, 0);    
    return 0;
}
