// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__synch.h"

int sem_init(sem_t* _Nonnull self, int value)
{
    atomic_init(&self->value, value);
    return 0;
}
