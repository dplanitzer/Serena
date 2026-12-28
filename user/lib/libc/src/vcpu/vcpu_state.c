// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__vcpu.h"
#include <serena/_syscall.h>


int vcpu_state(vcpu_t _Nonnull vcpu, int flavor, vcpu_state_ref _Nonnull state)
{
    return (int)_syscall3(SC_vcpu_state, (vcpu) ? vcpu->id : VCPUID_SELF, flavor, state);
}

int vcpu_setstate(vcpu_t _Nonnull vcpu, int flavor, const vcpu_state_ref _Nonnull state)
{
    return (int)_syscall3(SC_vcpu_setstate, (vcpu) ? vcpu->id : VCPUID_SELF, flavor, state);
}
