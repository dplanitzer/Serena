// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__vcpu.h"
#include <serena/_syscall.h>


int vcpu_info(vcpu_t _Nonnull vcpu, int flavor, vcpu_info_ref _Nonnull info)
{
    return (int)_syscall3(SC_vcpu_info, (vcpu) ? vcpu->id : VCPUID_SELF, flavor, info);
}
