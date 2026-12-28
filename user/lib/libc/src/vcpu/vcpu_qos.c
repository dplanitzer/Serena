// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "__vcpu.h"
#include <serena/_syscall.h>


int vcpu_qos(vcpu_t _Nullable vcpu, int* _Nullable qos, int* _Nullable priority)
{
    vcpu_policy_t policy;

    const int r = (int)_syscall3(SC_vcpu_policy, (vcpu) ? vcpu->id : VCPUID_SELF, sizeof(vcpu_policy_t), &policy);
    if (r == 0) {
        if (qos) {
            *qos = policy.qos.grade;
        }
        if (priority) {
            *priority = policy.qos.priority;
        }
    }

    return r;
}

int vcpu_setqos(vcpu_t _Nullable vcpu, int qos, int priority)
{
    vcpu_policy_t policy;

    policy.version = sizeof(vcpu_policy_t);
    policy.qos.grade = qos;
    policy.qos.priority = priority;

    return (int)_syscall2(SC_vcpu_setpolicy, (vcpu) ? vcpu->id : VCPUID_SELF, &policy);
}
