// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__synch.h"

int sem_post(sem_t* _Nonnull self)
{
    atomic_int_fetch_add(&self->value, 1);
    woa_wakeup(&self->value, WAKEUP_ONE);
    
    return 0;
}
