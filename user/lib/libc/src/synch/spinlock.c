// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/spinlock.h>
#include <serena/vcpu.h>


void spin_lock(volatile spinlock_t* _Nonnull l)
{
    while(atomic_flag_test_and_set(&l->lock)) {
        vcpu_yield();
    }
}

bool spin_trylock(volatile spinlock_t* _Nonnull l)
{
    return !atomic_flag_test_and_set(&l->lock);
}

void spin_unlock(volatile spinlock_t* _Nonnull l)
{
    atomic_flag_clear(&l->lock);
}
