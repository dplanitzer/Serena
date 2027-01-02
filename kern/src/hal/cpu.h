// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef _CPU_H
#define _CPU_H 1

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdnoreturn.h>
#include <kpi/exception.h>

#ifdef __M68K__
#include <hal/hw/m68k/cpu.h>
#else
#error "don't know how to support this CPU architecture"
#endif

struct vcpu;


#ifdef BOOT_FROM_ROM
extern int cpu_verify_ram_4b(void* pSrc);
#endif

extern int cpu_guarded_read(void* _Nonnull src, void* _Nonnull buffer, size_t buffer_size);
extern int cpu_guarded_write(void* _Nonnull dst, const void* _Nonnull buffer, size_t buffer_size);

extern void cpu_sleep(void);
extern void cpu_halt(void);

// Enables the instruction cache
extern void cpu_enable_instruction_cache(int cpu_family);

// Flushes the instruction and branch caches. Must be called after new code was written
// to memory and before it is executed.
extern void cpu_flush_instruction_cache(int cpu_family);

extern void cpu_enable_branch_cache(int flag);
extern void cpu_clear_branch_cache(void);

// Called by the HAL when a CPU exception is triggered. 'vp' is the vcpu in
// question. 'utp' is the trampoline frame. The cpu_full_state_t with the saved
// CPU state and the exception frame sits right above it. cpu_exception() sets
// vp->excpt_sa to this save area unless it returns 0 without touching the vcpu
// exception state (68060 branch prediction error).
extern int cpu_exception(struct vcpu* _Nonnull vp, excpt_0_frame_t* _Nonnull utp);
extern void cpu_exception_return(struct vcpu* _Nonnull vp, int excpt_hand_ret);

// User space function to trigger the return from an exception handler
extern void _excpt_return(void);

// Injects a call to sig_urgent() into user space of the currently active vcpu.
// This is done if we detect that the currently running vcpu is running in user
// space and has a signal pending that requires urgent delivery. The sig_urgent()
// system call itself does nothing but it gives the system call handler a chance
// to look at the pending signal and handle it as required.
// Note that we set up the sig_urgent() injection in such a way that it can return
// back to user space and that the vcpu will be able to continue with whatever
// it was doing before the injection. We do this by pushing a RTS frame on the
// vcpu's user stack that will guide the vcpu back to the original point of
// interruption.
// Also note that we ensure that we do not try to inject a sig_urgent while the
// vcpu is still executing inside an earlier sig_urgent injection.
extern void cpu_inject_sigurgent(excpt_frame_t* _Nonnull efp);

_Noreturn extern void cpu_non_recoverable_error(uint32_t rgb4);


extern uintptr_t usp_get(void);
extern void usp_set(uintptr_t sp);

#endif /* _CPU_H */
