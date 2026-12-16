//
//  fatal.c
//  kernel
//
//  Created by Dietmar Planitzer on 8/16/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <assert.h>
#include <hal/cpu.h>
#include <hal/irq.h>
#include <kern/kernlib.h>
#include <kern/log.h>
#include <kdispatch/kdispatch.h>
#include <process/Process.h>
#include <sched/vcpu.h>


_Noreturn void vfatal(const char* _Nonnull format, va_list ap)
{
    // We may have been called from an interrupt handler, the scheduler or while
    // holding some lock. So we mask all IRQs to prevent any further context
    // switches and we don't take any locks from here on.
    irq_set_mask(IRQ_MASK_ALL);

    if (log_panic()) {
        log_panic_vprintf(format, ap);
        cpu_halt();
    }
    else {
        log_panic_vprintf(format, ap);

        // Store a pointer to the (NUL terminated) panic message at address 0
        // so that it can be found in a memory dump.
        *(const char* volatile *)0 = log_buffer();
        cpu_non_recoverable_error(0x039e);
    }
    /* NOT REACHED */
}

_Noreturn void fatal(const char* _Nonnull format, ...)
{
    va_list ap;
    
    va_start(ap, format);
    vfatal(format, ap);
    va_end(ap);
}
_Noreturn void fatalError(const char* _Nonnull filename, int line, int err)
{
    fatal("Fatal Error: %d at %s:%d", err, filename, line);
}

_Noreturn void fatalAbort(const char* _Nonnull funcname, int line)
{
    fatal("Abort: %s:%d", funcname, line);
}

void _Assert_failed0(void)
{
    abort();
}

void _Assert_failed1(int lineno, const char* _Nonnull _Restrict funcname)
{
    fatal("%s:%d: assertion failed.\n", funcname, lineno);
}

void _Assert_failed2(int lineno, const char* _Nonnull _Restrict funcname, const char* _Nonnull _Restrict expr)
{
    fatal("%s:%d: assertion '%s' failed.\n", funcname, lineno, expr);
}

void _Assert_failed3(const char* _Nonnull _Restrict filename, int lineno, const char* _Nonnull _Restrict funcname, const char* _Nonnull _Restrict expr)
{
    fatal("%s:%s:%d: assertion '%s' failed.\n", filename, funcname, lineno, expr);
}

_Noreturn void _Try_bang_failed1(int lineno, const char* _Nonnull funcname, errno_t err)
{
    fatal("Fatal Error: %d at %s:%d", err, funcname, lineno);
}

_Noreturn void _Try_bang_failed2(const char* _Nonnull filename, int lineno, const char* _Nonnull funcname, errno_t err)
{
    fatal("Fatal Error: %d at %s:%s:%d", err, filename, funcname, lineno);
}

_Noreturn void _Try_bang_failed0(void)
{
    abort();
}

_Noreturn void _fatalException(void* _Nonnull ksp)
{
    // Mask IRQs while we collect information about the crashed vcpu (see vfatal())
    irq_set_mask(IRQ_MASK_ALL);

    vcpu_t vp = vcpu_current();
    const cpu_full_state_t* sa = vp->excpt_sa;
    excpt_frame_t* efp = (excpt_frame_t*)&sa->b.ef;
    const bool is_user = excpt_frame_isuser(efp);
    char* sp = (is_user) ? (char*)sa->b.usp : ksp;
    char* stk_base = (is_user) ? vp->user_stack.base : vp->kernel_stack.base;
    char* stk_initial = (is_user) ? (char*)stk_getinitialsp(&vp->user_stack) : (char*)stk_getinitialsp(&vp->kernel_stack);
    kdispatch_t dq = kdispatch_current_queue();

    static char dq_nam[KDISPATCH_MAX_NAME_LENGTH + 1];
    static char proc_name[32 + 1];

    // Neither function takes a lock. The lock may be held by the crashed vcpu
    if (dq) {
        kdispatch_name(dq, dq_nam, KDISPATCH_MAX_NAME_LENGTH + 1);
    }
    Process_GetNameUnlocked(vp->proc, proc_name, sizeof(proc_name));


    fatal(
        "\033[?25l\nException %hx Format %hhx From %s  \n"
        "\n"
        "D0 %08lx D1 %08lx D2 %08lx D3 %08lx  \n"
        "D4 %08lx D5 %08lx D6 %08lx D7 %08lx  \n"
        "A0 %08lx A1 %08lx A2 %08lx A3 %08lx  \n"
        "A4 %08lx A5 %08lx A6 %08lx A7 %08lx  \n"
        "PC %08lx SR %04hx  \n"
        "\n"
        "%s %08lx - %08lx  \n"
        "EXCPT @ %08lx  \n"
        "FAULT @ %08lx  \n"
        "\n"
        "VCPU %08lx id=%u grp=%u  \n"
        "PROC %08lx id=%d name=\"%s\"  \n"
        "DISP %08lx name=\"%s\"  ",
        excpt_frame_getvecnum(efp),
        excpt_frame_getformat(efp),
        (is_user) ? "USR" : "KERN",

        (unsigned long)sa->b.d[0], (unsigned long)sa->b.d[1], (unsigned long)sa->b.d[2], (unsigned long)sa->b.d[3],
        (unsigned long)sa->b.d[4], (unsigned long)sa->b.d[5], (unsigned long)sa->b.d[6], (unsigned long)sa->b.d[7],
        (unsigned long)sa->b.a[0], (unsigned long)sa->b.a[1], (unsigned long)sa->b.a[2], (unsigned long)sa->b.a[3],
        (unsigned long)sa->b.a[4], (unsigned long)sa->b.a[5], (unsigned long)sa->b.a[6], (unsigned long)sp,
        (unsigned long)excpt_frame_getpc(efp), excpt_frame_getsr(efp),
        (is_user) ? "USTK" : "KSTK", (unsigned long)stk_base, (unsigned long)stk_initial,
        (unsigned long)efp,
        (unsigned long)vp->excpt_state.fault_addr,
        (unsigned long)vp, vp->id, vp->group_id,
        (unsigned long)vp->proc, Process_GetId(vp->proc), proc_name,
        (unsigned long)dq, (dq) ? dq_nam : ""
    );
}
