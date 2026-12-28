// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "__vcpu.h"
#include <serena/_syscall.h>


int vcpu_suspend(vcpu_t _Nullable vcpu)
{
    return (int)_syscall1(SC_vcpu_suspend, (vcpu) ? vcpu->id : VCPUID_SELF);
}

void vcpu_resume(vcpu_t _Nonnull vcpu)
{
    (void)_syscall1(SC_vcpu_resume, vcpu->id);
}
