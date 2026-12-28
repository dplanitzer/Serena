// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _SERENA_VCPU_H
#define _SERENA_VCPU_H 1

#include <_cmndef.h>
#include <_noreturn.h>
#include <stdint.h>
#include <kpi/vcpu.h>

__CPP_BEGIN

struct vcpu_key;
typedef struct vcpu_key* vcpu_key_t;


// Generates a new process-wide unique vcpu group id
extern vcpuid_t new_vcpu_groupid(void);


// Returns the identity of the vcpu on which the caller is executing.
extern vcpu_t _Nonnull vcpu_self(void);

// Returns the identity of the main vcpu of the calling process. The main vcpu
// of a process is the first vcpu that got attached to the process.
extern vcpu_t _Nonnull vcpu_main(void);


extern vcpuid_t vcpu_id(vcpu_t _Nonnull self);
extern vcpuid_t vcpu_groupid(vcpu_t _Nonnull self);


// Relinquishes the vcpu on which this call is executed back to the system and
// makes it available for reuse. This is the same as returning from the vcpu
// top-level function invocation.
_Noreturn extern void vcpu_relinquish_self(void);

extern int vcpu_suspend(vcpu_t _Nullable vcpu);
extern void vcpu_resume(vcpu_t _Nonnull vcpu);

extern void vcpu_yield(void);

// Gets/sets the scheduling QoS parameters of vcpu 'vcpu'.
extern int vcpu_qos(vcpu_t _Nullable vcpu, int* _Nullable qos, int* _Nullable priority);
extern int vcpu_setqos(vcpu_t _Nullable vcpu, int qos, int priority);


// Gets/sets the requested state of the vcpu 'vcpu'. Supported state values are
// defined by the VCPU_STATE_XXX family of defines. Note that some states are
// read-only.
// Another vcpu has to be suspended first. Be careful when you change the state of
// a vcpu that is still inside a system call, because it is waiting there or because
// it has suspended itself: the system call will overwrite the result register once
// it returns (m68k: d0 and also d1 if the system call fails). This does not happen
// if the vcpu was suspended at the end of a system call. The result is already in
// place there and you may change it.
extern int vcpu_state(vcpu_t _Nonnull vcpu, int flavor, vcpu_state_ref _Nonnull state);
extern int vcpu_setstate(vcpu_t _Nonnull vcpu, int flavor, const vcpu_state_ref _Nonnull state);


// Returns information about a VCPU. 'flavor' selects the kinds of information
// that should be returned.
extern int vcpu_info(vcpu_t _Nonnull vcpu, int flavor, vcpu_info_ref _Nonnull info);


extern vcpu_key_t _Nullable vcpu_key_create(void (* _Nullable destructor)(void*));
extern void vcpu_key_delete(vcpu_key_t _Nullable key);

extern void *vcpu_specific(vcpu_key_t _Nonnull key);
extern int vcpu_setspecific(vcpu_key_t _Nonnull key, const void* _Nullable value);

__CPP_END

#endif /* _SERENA_VCPU_H */
