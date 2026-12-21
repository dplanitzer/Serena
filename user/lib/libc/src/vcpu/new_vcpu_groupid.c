// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "__vcpu.h"
#include <serena/spinlock.h>


vcpuid_t new_vcpu_groupid(void)
{
    static spinlock_t l;
    static vcpuid_t id = VCPUID_DEFAULT_GROUP;

    spin_lock(&l);
    const newid = ++id;
    spin_unlock(&l);

    return newid;
}
