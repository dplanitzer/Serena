// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <assert.h>
#include <console/Console.h>
#include <hal/cpu.h>
#include <hal/irq.h>
#include <kern/kernlib.h>
#include <kern/log.h>
#include <kdispatch/kdispatch.h>
#include <process/ProcessManager.h>
#include <sched/vcpu.h>


// Start and end of the kernel text segment and of the kernel data and BSS segments
extern char _text, _etext, _data, _ebss;

// True once the register dump has been printed and we're looking for the owners
// of the PC and the fault address
static bool gIsFindingOwners;


// Halts the machine after the panic message has been printed. 'hasConsole' is
// the return value of log_panic().
_Noreturn static void halt_after_panic(bool hasConsole)
{
    if (hasConsole) {
        cpu_halt();
    }
    else {
        // Store a pointer to the (NUL terminated) panic message at address 0
        // so that it can be found in a memory dump.
        *(const char* volatile *)0 = log_buffer();
        cpu_non_recoverable_error(0x039e);
    }
    /* NOT REACHED */
}

_Noreturn void vfatal(const char* _Nonnull format, va_list ap)
{
    // We may have been called from an interrupt handler, the scheduler or while
    // holding some lock. So we mask all IRQs to prevent any further context
    // switches and we don't take any locks from here on.
    irq_disable();

    const bool hasConsole = log_panic();
    log_panic_vprintf(format, ap);
    halt_after_panic(hasConsole);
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

// Prints what the memory at 'addr' is used for: kernel code or data, or the
// process that it belongs to. The offset of a program address can be looked up in
// the link map of the program.
static void print_memory_owner(const char* _Nonnull label, const void* _Nullable addr)
{
    const char* p = (const char*)addr;
    proc_mem_info_t info;

    log_panic_printf("\n%s ", label);

    if (p >= &_text && p < &_etext) {
        log_panic_printf("kernel code");
    }
    else if (p >= &_data && p < &_ebss) {
        log_panic_printf("kernel data");
    }
    else if (gProcessManager && ProcessManager_GetMemoryInfoUnlocked(gProcessManager, addr, &info)) {
        log_panic_printf("\"%s\" id=%d ", info.name, info.pid);

        switch (info.kind) {
            case PROC_MEM_PROGRAM:
                log_panic_printf("program + %08lx", (unsigned long)info.offset);
                break;

            case PROC_MEM_USER_STACK:
                log_panic_printf("user stack of vcpu %u", info.vcpuid);
                break;

            case PROC_MEM_KERNEL_STACK:
                log_panic_printf("kernel stack of vcpu %u", info.vcpuid);
                break;

            default:
                log_panic_printf("memory %08lx + %08lx", (unsigned long)info.base, (unsigned long)info.offset);
                break;
        }
    }
    else {
        log_panic_printf("no owner");
    }
}

_Noreturn void _fatalException(void* _Nonnull ksp)
{
    // Mask IRQs while we collect information about the crashed vcpu (see vfatal())
    irq_disable();

    if (gIsFindingOwners) {
        // We crashed while looking for the memory owners because some kernel data
        // structure is damaged. Keep the information about the original exception
        // on the screen.
        halt_after_panic(gConsole != NULL);
    }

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


    const bool hasConsole = log_panic();
    log_panic_printf(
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


    // Do this last because it walks kernel data structures that may be damaged
    const void* fault_addr = (const void*)vp->excpt_state.fault_addr;

    gIsFindingOwners = true;
    log_panic_printf("\n");
    print_memory_owner("PC   :", (const void*)excpt_frame_getpc(efp));
    print_memory_owner("FAULT:", fault_addr);

    halt_after_panic(hasConsole);
}
