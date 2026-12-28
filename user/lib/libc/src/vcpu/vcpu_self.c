// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "__vcpu.h"
#include <serena/_syscall.h>


vcpu_t _Nonnull vcpu_self(void)
{
    return (vcpu_t)_syscall_raw(SC_vcpu_getdata);
}

vcpu_t _Nonnull vcpu_main(void)
{
    return &__g_main_vcpu;
}
