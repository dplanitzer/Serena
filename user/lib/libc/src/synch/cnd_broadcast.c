// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

//  Based on: https://locklessinc.com/articles/mutex_cv_futex/

#include "__synch.h"

int cnd_broadcast(cnd_t* _Nonnull self)
{
    atomic_int_fetch_add(&self->seq, 1);
    woa_wakeup(&self->seq, WAKEUP_ALL);

    return 0;
}
