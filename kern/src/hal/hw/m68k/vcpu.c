// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include <assert.h>
#include <limits.h>
#include <string.h>
#include <ext/math.h>
#include <sched/vcpu.h>

extern void fpu_idle_fsave(char* _Nonnull fsave);


static char g_fpu_idle_fsave[FPU_MAX_FSAVE_SIZE];

// Offset of the byte in a fsave frame that is 0 if the frame is a NULL frame:
// the version byte (0) on the 68881/68882/68040 and the frame format byte (2)
// on the 68060. Used by the SAVE_FPU_STATE and RESTORE_FPU_STATE macros (cpu.i)
uint32_t g_fsave_format_offset;

void vcpu_platform_init(void)
{
    const int fpu = cpu_68k_fpu(g_sys_desc->cpu_subtype);

    g_fsave_format_offset = (fpu == CPU_FPU_68060) ? 2 : 0;

    if (fpu > CPU_FPU_NONE) {
        fpu_idle_fsave(g_fpu_idle_fsave);
    }
}

// Returns the required minimum kernel stack size
size_t min_vcpu_kernel_stack_size(void)
{
    // Minimum kernel stack size is 4 * sizeof(cpu_save_area_max_size) + 256
    // 4x -> syscall + cpu exception + cpu exception (double fault) + csw
    // 8 words -> private copy of the system call number and arguments
    return 4*(sizeof(excpt_frame_t) + sizeof(cpu_full_state_t)) + 8*sizeof(uint32_t) + 256;
}

struct func_frame {
    void* ret_addr;
    void* arg;
};

// Number of bytes that we leave unused at the top of a user stack. _syscall() always
// reads the system call number and the maximum number of arguments from the stack,
// even if the caller has passed fewer. This must not run past the end of the stack.
#define USER_STACK_GAP  32

void vcpu_hard_reset_stacks(vcpu_t _Nonnull self, vcpu_func_t _Nonnull func, void* _Nullable _Weak arg, VoidFunc_0 _Nonnull ret_func, bool isUser, bool bEnableInterrupts)
{
    assert(self->run_state == VCPU_STATE_SUSPENDED);
    assert(func != NULL);
    assert(ret_func != NULL);

    uintptr_t ksp = stk_getinitialsp(&self->kernel_stack);
    uintptr_t usp = 0;
    struct func_frame* fp;


    // User stack:
    //
    // We push the argument and a rts return address that will invoke 'ret_func'
    // when the top-level user space function attempts to return. The gap above it
    // stays unused.
    //
    //
    // Kernel stack:
    //
    // The initial kernel stack frame looks like this:
    // SP + 12: 'arg'
    // SP +  8: RTS address ('ret_func' entry point)
    // SP +  0: format #0 CPU exception stack frame (8 byte size)
    //
    // See __sched_switch_context for an explanation of why we need to push a
    // format #0 exception stack frame here.
    if (isUser) {
        usp = stk_getinitialsp(&self->user_stack);
        usp = sp_grow(usp, USER_STACK_GAP + sizeof(struct func_frame));
        fp = (struct func_frame*)usp;
    }
    else {
        ksp = sp_grow(ksp, sizeof(struct func_frame));
        fp = (struct func_frame*)ksp;
    }
    fp->arg = arg;
    fp->ret_addr = (void*)ret_func;


    // Create the initial context switch state. This state is stored on the
    // kernel stack and will be consumed by the first context switch to this
    // new vcpu.
    //
    // Integer state: zeroed out
    // Floating-point state: establishes IEEE 754 standard defaults (non-signaling exceptions, round to nearest, extended precision)
    // 
    // General save area layout (high to low addresses):
    // ksp-0:    exception frame type    |
    // ksp-2:    pc                      |  Exception stack frame type #0
    // ksp-6:    sr                      |
    // ksp-8:    a[7]                       a6 to a0
    // ksp-36:   d[8]                       d7 to d0
    // ksp-68:   usp                        user stack pointer
    // ksp-72:   fpu_save[216]              fsave frame storage area of 216 bytes
    // ksp-288:  fp[8]                      fp7 to fp0
    // ksp-384:  fpcr
    // ksp-388:  fpsr
    // ksp-392:  fpiar
    // ################     <--- kernel stack pointer
    // -------------------------------------------------------------------------
    //
    // Initial save area layout (high to low addresses):
    // ksp-0:    exception frame type    |
    // ksp-2:    pc                      |  Exception stack frame type #0
    // ksp-6:    sr                      |
    // ksp-8:    a[7]                       a6 to a0
    // ksp-36:   d[8]                       d7 to d0
    // ksp-68:   usp                        user stack pointer
    // ksp-72:   fpu_save[216]              fsave NULL frame, 4 bytes (this causes the FPU to reset its user state)
    // ksp-288:  fp[8]                      0 (dummy value, not used since we frestore a NULL frame)
    // ksp-384:  fpcr                       0 (dummy value, not used since we frestore a NULL frame)
    // ksp-388:  fpsr                       0 (dummy value, not used since we frestore a NULL frame)
    // ksp-392:  fpiar                      0 (dummy value, not used since we frestore a NULL frame)
    // ################     <--- kernel stack pointer
    cpu_full_state_t* csw_sa = (cpu_full_state_t*)(ksp - sizeof(cpu_full_state_t));
    memset(csw_sa, 0, sizeof(cpu_full_state_t));

    // We do not setup the kernel stack pointer (a[7]) here because the csw
    // restore loads a[7] from vp->csw_sa
    csw_sa->b.usp = usp;
    csw_sa->b.ef.fv = 0;
    csw_sa->b.ef.pc = (uintptr_t)func;
    csw_sa->b.ef.sr = (isUser) ? 0 : CPU_SR_S;
    if (!bEnableInterrupts) {
        csw_sa->b.ef.sr |= CPU_SR_IE_MASK;   // IRQs should be disabled
    }
    
    self->csw_sa = csw_sa;
}

void vcpu_reset_user_stack(vcpu_t _Nonnull self, vcpu_func_t _Nonnull func, void* _Nullable _Weak arg, VoidFunc_0 _Nonnull ret_func)
{
    assert(func != NULL);
    assert(ret_func != NULL);

    uintptr_t usp = stk_getinitialsp(&self->user_stack);
    struct func_frame* fp;
    
    usp = sp_grow(usp, USER_STACK_GAP + sizeof(struct func_frame));
    fp = (struct func_frame*)usp;
    fp->arg = arg;
    fp->ret_addr = (void*)ret_func;


    // Update the system call save area so that it points to the new usp and
    // 'func' as the new PC
    cpu_basic_state_t* sa = vcpu_current()->syscall_sa;

    sa->usp = usp;
    sa->ef.pc = (uintptr_t)func;
}

// The context switch save area holds the user space integer state if 'self' was
// switched out while it was executing in user space or if it hasn't run yet.
// It holds kernel state if 'self' was switched out inside the kernel (eg it
// was suspended at the end of a system call or it is waiting inside a system
// call). The user space integer state is in the system call save area in this
// case. The floating point state is always in the context switch save area
// because the kernel doesn't use the FPU.
errno_t vcpu_get_user_save_areas_np(vcpu_t _Nonnull self, cpu_basic_state_t* _Nullable * _Nonnull pOutBp, cpu_float_state_t* _Nullable * _Nonnull pOutFp)
{
    cpu_basic_state_t* bp = &self->csw_sa->b;

    if ((bp->ef.sr & CPU_SR_S) == CPU_SR_S) {
        if (!vcpu_is_user(self) || self->syscall_sa == NULL) {
            return EINVAL;
        }
        bp = self->syscall_sa;
    }

    *pOutBp = bp;
    *pOutFp = &self->csw_sa->f;
    return EOK;
}


void _cpu_set_basic_state(cpu_basic_state_t* _Nonnull dp, const vcpu_state_m68k_t* _Nonnull sp)
{
    // See _cpu_set_basic_state().
    for (int i = 0; i < 7; i++) {
        dp->a[i] = sp->a[i];
        dp->d[i] = sp->d[i];
    }
    dp->usp = sp->a[7];
    dp->d[7] = sp->d[7];

    dp->ef.pc = sp->pc;
    dp->ef.sr &= 0xff00;
    dp->ef.sr |= sp->sr & 0xff;     // update CCR only
}

void _cpu_set_float_state(cpu_float_state_t* _Nonnull dp, const vcpu_state_m68k_float_t* _Nonnull sp)
{
    dp->fpcr = sp->fpcr;
    dp->fpiar = sp->fpiar;
    dp->fpsr = sp->fpsr;

    for (int i = 0; i < 8; i++) {
        dp->fp[i] = sp->fp[i];
    }


    // Replace the old fsave with an idle fsave. This ensures that eg a
    // deferred exception that might have been triggered by the previous FPU
    // state will be abandoned.
    memcpy(dp->fsave, g_fpu_idle_fsave, FPU_MAX_FSAVE_SIZE);
}


void _cpu_get_basic_state(vcpu_state_m68k_t* _Nonnull dp, const cpu_basic_state_t* _Nonnull sp)
{
    for (int i = 0; i < 7; i++) {
        dp->a[i] = sp->a[i];
        dp->d[i] = sp->d[i];
    }
    dp->a[7] = sp->usp;
    dp->d[7] = sp->d[7];

    dp->pc = sp->ef.pc;
    dp->sr = sp->ef.sr & 0x00ff;      // read CCR only
}

void _cpu_get_float_state(vcpu_state_m68k_float_t* _Nonnull dp, const cpu_float_state_t* _Nonnull sp)
{
    if (!cpu_is_null_fsave(&sp->fsave[0])) {
        dp->fpcr = sp->fpcr;
        dp->fpiar = sp->fpiar;
        dp->fpsr = sp->fpsr;

        for (int i = 0; i < 8; i++) {
            dp->fp[i] = sp->fp[i];
        }
    }
    else {
        dp->fpcr = 0;
        dp->fpiar = 0;
        dp->fpsr = 0;

        for (int i = 0; i < 8; i++) {
            dp->fp[i] = (float96_t){0};
        }
    }
}
