// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "__vcpu.h"


int* _Nonnull __vcpu_errno(void)
{
    return &vcpu_self()->uerrno;
}
