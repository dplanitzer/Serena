// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__synch.h"
#include <stddef.h>

int sem_wait(sem_t* _Nonnull self)
{
    int err = 0;

    for (;;) {
        if (__sem_trywait(self)) {
            break;
        }

        if (woa_wait(&self->value, 0, 0, NULL) != 0) {
            err = errno;
            break;
        }
    }

    return err;
}
