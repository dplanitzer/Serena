// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "__vcpu.h"
#include <stdlib.h>
#include <serena/spinlock.h>
#include <kpi/syscall.h>


vcpu_key_t _Nullable vcpu_key_create(vcpu_destructor_t _Nullable destructor)
{
    vcpu_key_t key = malloc(sizeof(struct vcpu_key));

    if (key) {
        key->qe = DEQUE_NODE_INIT;
        key->destructor = destructor;

        spin_lock(&__g_lock);
        deque_add_last(&__g_vcpu_keys, &key->qe);
        spin_unlock(&__g_lock);
    }
    return key;
}

void vcpu_key_delete(vcpu_key_t _Nullable key)
{
    if (key && key != __os_dispatch_key) {
        spin_lock(&__g_lock);
        deque_remove(&__g_vcpu_keys, &key->qe);
        spin_unlock(&__g_lock);

        free(key);
    }
}
