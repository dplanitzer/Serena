//
//  serena/sem_wait.c
//  libc
//
//  Created by Dietmar Planitzer on 5/8/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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
