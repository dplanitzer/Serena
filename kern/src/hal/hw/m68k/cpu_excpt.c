//
//  machine/hw/m68k/cpu_excpt.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/9/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <hal/cpu.h>
#include <kern/kernlib.h>
#include <kpi/exception.h>
#include <process/Process.h>


// User exception frame layout before entering the user exception handler
struct u_excpt_frame {
    void*           ret_addr;
    void*           arg;
    excpt_info_t*   ei_ptr;

    excpt_info_t    ei;
};

// User exception frame layout after exiting the user exception handler.
struct u_excpt_frame_ret {
    void*           arg;
    excpt_info_t*   ei_ptr;

    excpt_info_t    ei;
};


// Used by cpu_asm.s
int8_t g_excpt_frame_size[16] = {8, 8, 12, 12, 16, 0, 0, 60, 0, 20, 32, 92, 0, 0, 0, 0};


static int get_ecode(int cpu_family, int cpu_code, excpt_frame_t* _Nonnull efp)
{
    switch (cpu_code) {
        case CPU_VEC_BUS_ERR:     // MC68040, MC68060: Access Fault
            if ((cpu_family == CPU_FAMILY_68040 && excpt_frame_getformat(efp) == 7 && (efp->u.f7.ssw & SSW7_MA) == SSW7_MA)
                || (cpu_family == CPU_FAMILY_68060 && excpt_frame_getformat(efp) == 4) && fslw_is_misaligned_rmw(efp->u.f4_access_error.fslw)) {
                return EXCPT_DATA_MISALIGNED;
            }
            else {
                return EXCPT_PAGE_ERROR;
            }

        case CPU_VEC_ADR_ERR:
            return EXCPT_INSTRUCTION_MISALIGNED;

        case CPU_VEC_ILLEGAL:
        case CPU_VEC_LINE_A:
        case CPU_VEC_PMMU_ACCESS:     // MC68851 PMMU is turned off and user space tries ot execute a PVALID instruction
        case CPU_VEC_UNIMPL_EA:       // MC68060  (TBD) -> 68060SP
        case CPU_VEC_UNIMPL_INST:     // MC68060  64 bit MULx.L/DIVx.L are emulated by __cpu_unimpl_integer_060. Everything else -> (TBD) 68060SP
        case CPU_VEC_EMU_INT:         // MC68060  (TBD) -> 68060SP
            return EXCPT_ILLEGAL_INSTRUCTION;

        case CPU_VEC_LINE_F:
            if (cpu_family < CPU_FAMILY_68060 || (cpu_family >= CPU_FAMILY_68060 && excpt_frame_getformat(efp) == 4)) {
                // Either a < 68060 CPU with no FPU present (e.g. 68LC040 or 68030 with no 68881/68882 co-proc)
                // or a MC68060 class CPU with FPU disabled or a MC68LC060/MC68EC060 (no FPU)
                return EXCPT_ILLEGAL_INSTRUCTION;
            }
            else {
                // (TBD) if MC68040 then -> 68040FPSP; if MC68060 then -> 68060SP
                return EXCPT_ILLEGAL_INSTRUCTION;
            }

        case CPU_VEC_ZERO_DIV:
            return EXCPT_INT_DIVIDE_BY_ZERO;

        case CPU_VEC_PRIV_VIO:
            return EXCPT_PRIV_INSTRUCTION;

        case CPU_VEC_TRACE:
            return EXCPT_SINGLE_STEP;

        case CPU_VEC_CHK:
            return EXCPT_BOUNDS_EXCEEDED;

        case CPU_VEC_TRAP_0:
        case CPU_VEC_TRAP_1:
        case CPU_VEC_TRAP_2:
        case CPU_VEC_TRAP_4:
        case CPU_VEC_TRAP_5:
        case CPU_VEC_TRAP_6:
        case CPU_VEC_TRAP_7:
        case CPU_VEC_TRAP_8:
        case CPU_VEC_TRAP_9:
        case CPU_VEC_TRAP_10:
        case CPU_VEC_TRAP_11:
        case CPU_VEC_TRAP_12:
        case CPU_VEC_TRAP_13:
        case CPU_VEC_TRAP_14:
        case CPU_VEC_TRAP_15:
            return EXCPT_SOFT_INTERRUPT;

        case CPU_VEC_TRAP_3:
            return EXCPT_BREAKPOINT;

        case CPU_VEC_TRAPcc:      // MC68881, MC68882, MC68851
            if (!excpt_frame_ishw(efp)) {
                // excpt_raise(EXCPT_INT_OVERFLOW). The frame address is the
                // user supplied fault address and not an instruction address
                return EXCPT_INT_OVERFLOW;
            }
            if (excpt_frame_getformat(efp) == 2 && *((uint16_t*)efp->u.f2.addr) == 0x4E76 /*TRAPV*/) {
                return EXCPT_INT_OVERFLOW;
            }
            else {
                return EXCPT_SOFT_INTERRUPT;
            }

        case CPU_VEC_FPU_BRANCH_UO:
        case CPU_VEC_FPU_SNAN:
            return EXCPT_FLT_NAN;

        case CPU_VEC_FPU_INEXACT:
            return EXCPT_FLT_INEXACT;

        case CPU_VEC_FPU_DIV_ZERO:
            return EXCPT_FLT_DIVIDE_BY_ZERO;

        case CPU_VEC_FPU_UNDERFLOW:
            return EXCPT_FLT_UNDERFLOW;

        case CPU_VEC_FPU_OP_ERR:
        case CPU_VEC_FPU_UNIMPL_TY:   // MC68040
            return EXCPT_FLT_OPERAND;

        case CPU_VEC_FPU_OVERFLOW:
            return EXCPT_FLT_OVERFLOW;

        case CPU_VEC_UNINIT_IRQ:
        case CPU_VEC_SPUR_IRQ:
        case CPU_VEC_IRQ_7:           // NMI
        case CPU_VEC_COPROC:          // MC68881, MC68882, MC68851
        case CPU_VEC_FORMAT:
        case CPU_VEC_MMU_CONFIG:      // MC68030 MMU, MC68851 PMMU
        case CPU_VEC_PMMU_ILLEGAL:    // MC68851 PMMU
            return -1;

        case CPU_VEC_USER_VEC + 0:
            return (!excpt_frame_ishw(efp)) ? EXCPT_FORCED_ABORT : -1;

        case CPU_VEC_USER_VEC + 1:
            return (!excpt_frame_ishw(efp)) ? EXCPT_USER : -1;

        case CPU_VEC_USER_VEC + 2:
            return (!excpt_frame_ishw(efp)) ? EXCPT_USER_2 : -1;

        default:
            // any of these exceptions imply:
            // - buggy kernel code (e.g. bug in MMU config code)
            // - corrupted kernel memory
            // - hardware fault
            // - unknow exception type
            // we'll halt the system
            return -1;
    }
}

static uintptr_t get_fault_addr(int cpu_family, const excpt_frame_t* _Nonnull efp)
{
    // MC68020UM, p6-27 (152)ff
    switch (excpt_frame_getformat(efp)) {
        case 0x0:
        case 0x1:
            return efp->pc;

        case 0x2:
            if (excpt_frame_ishw(efp) && excpt_frame_getvecnum(efp) == CPU_VEC_ADR_ERR) {
                // MC68040, MC68060: the address field holds the branch target
                // address with A0 cleared [MC68060UM, p8-7]. Return the odd
                // address that the CPU tried to fetch from
                return efp->u.f2.addr | 1;
            }
            return efp->u.f2.addr;

        case 0x3:
            return efp->u.f3.ea;

        case 0x4:
            if (cpu_family == CPU_FAMILY_68040) {
                // MC68LC040 (no FPU)
                // MC68EC040 (no FPU, no MMU)
                // We return the PC of the faulted FP instruction to align us with
                // the standard illegal instruction exception type
                return efp->u.f4_line_f.pcFaultedInstr;
            }
            else if (cpu_family >= CPU_FAMILY_68060) {
                if (excpt_frame_getvecnum(efp) == CPU_VEC_LINE_F) {
                    // Floating-point disabled exception (MC68LC060, MC68EC060
                    // or FPU disabled). SP+8 holds the effective address of
                    // the memory operand and SP+12 the PC of the faulted FP
                    // instruction [MC68060UM, p8-9]. Same as the 68040 case
                    return efp->u.f4_line_f.pcFaultedInstr;
                }
                return efp->u.f4_access_error.faddr;
            }
            else {
                return 0;
            }

        case 0x7:
            return efp->u.f7.fa;

        case 0x9:
            return efp->u.f9.ia;

        case 0xA:
        case 0xB:
            // format $A is a subset of format $B
            // Instruction stream faults: the stage C word is at PC + 2 and the
            // stage B word at PC + 4 (short frame). The long frame stores the
            // stage B address and stage C is 2 bytes below it [MC68020UM, p6-22].
            // Address errors only set the rerun bits and we return the PC.
            if (sswab_is_datafault(efp->u.fa.ssw)) {
                return efp->u.fa.dataCycleFaultAddress;
            }
            else if ((efp->u.fa.ssw & SSWAB_FC) == SSWAB_FC) {
                return (excpt_frame_getformat(efp) == 0xB) ? efp->u.fb.stageBAddress - 2 : efp->pc + 2;
            }
            else if ((efp->u.fa.ssw & SSWAB_FB) == SSWAB_FB) {
                return (excpt_frame_getformat(efp) == 0xB) ? efp->u.fb.stageBAddress : efp->pc + 4;
            }
            else {
                return efp->pc;
            }

        default:
            return 0;
    }
}

static void fp_fsave_fixup(struct vcpu* _Nonnull vp)
{
    const int fpu_type = cpu_68k_fpu(g_sys_desc->cpu_subtype);

    if (fpu_type == CPU_FPU_68881 || fpu_type == CPU_FPU_68882) {
        // MC68881/MC68882 User's Manual, page 5-10 (211)
        // Bit 27 in the BIU flags of the idle frame is 0 while an exception is
        // pending. Setting it clears the pending exception. Otherwise the FPU
        // would take the same exception again after the frestore.
        fsave_frame_t* fsp = (fsave_frame_t*)vp->excpt_sa->f.fsave;

        if (fsp->null.format == FSAVE_FORMAT_881_IDLE) {
            fsp->idle881.biu_flags |= BIU_FP_EXCPT_PENDING;
        }
        else if (fsp->null.format == FSAVE_FORMAT_882_IDLE) {
            fsp->idle882.biu_flags |= BIU_FP_EXCPT_PENDING;
        }
        return;
    }

    if (fpu_type == CPU_FPU_68060) {
        // 68060UM, page 6-37
        struct m68060_fsave_frame* fsave_p = (struct m68060_fsave_frame*)vp->excpt_sa->f.fsave;

        if (fsave_p->format == FSAVE_FORMAT_68060_EXCP) {
            fsave_p->format = FSAVE_FORMAT_68060_IDLE;
        }
        return;
    }
}

// MC68060UM, p8-25 (257)
// Returns true if the access error was caused by a branch prediction error
// only. The exception handler should just clear the branch cache and RTE in
// this case. Note that the steps for the other error kinds in the 68060UM
// (TTR, MMU, bus error) all leave at least one of the error bits below set.
static bool is_only_branch_pred_error_060(const excpt_frame_t* _Nonnull efp)
{
    const uint32_t fslw = efp->u.f4_access_error.fslw;
    const uint32_t other_errs = FSLW_PBE | FSLW_SBE | FSLW_PTA | FSLW_PTB | FSLW_IL
                              | FSLW_PF | FSLW_SP | FSLW_WP | FSLW_TWE | FSLW_RE
                              | FSLW_WE | FSLW_SEE;

    return fslw_is_branch_pred_error(fslw) && (fslw & other_errs) == 0;
}

// General exception information
// ------------------------------
// MC68020UM, p6-1 (126)ff
// MC68030UM, p9-1 (268)ff
// MC68040UM, p8-1 (220)ff, p9-20 (271)ff
// MC68060UM, p8-1 (233)ff
// MC68851UM, pC-1 (311)ff
// MC68881/MC68882 UM, p6-1 (218)ff
//
// VM/paging related information
// ------------------------------
// MC68020UM, p6-4 (129)ff, p6-22 (147); MC68851UM, pC-6 (316)ff, pC-21 (331) [context switch -> PSAVE/PRESTORE, bus error -> PTEST, 68851 style PTEs, 5 level PT, 0 TTRs]
// MC68030UM, p8-27 (294)ff, p9-1 (302)ff, p9-82 (383)ff [bus error -> PTEST, 68851 style PTEs, 5 level PT, 2 TTRs]
// MC68040UM, p8-24 (243)ff, p3-33 (84) [bus error -> PTEST, 68040 style PTEs, 3 level PT, 4 TTRs]
// MC68060UM, p8-5 (237), p8-21 (253)ff, p8-25 (257)ff, p4-1 (70)ff [bus error -> frame type $4, FSLW, 68040 style PTEs, 3 level PT, 4 TTRs]
//
// NOTES:
// - BUS ERROR: we do not attempt to repair bus errors in software for the following causes:
//  - unaligned data access
//  - physical RAM or I/O device does not exists
//  - I/O device does not allow access with certain data sizes
//
// - ADDRESS ERROR: we do not attempt to repair address errors in general (instructions have to be properly aligned)
// 
// - TRACE: currently not supported. Keep in mind that:
//  - 68040 bus error handler has to invoke the trace handler in software in some cases. See MC68040UM, p8-25 (244)
//
// This handler returns:
// *) 1 if the assembler portion should continue to invoke the user space exception handler
// *) 0 if the assembler portion should immediately do a cpu_exception_return instead
int cpu_exception(struct vcpu* _Nonnull vp, excpt_0_frame_t* _Nonnull utp)
{
    // The exception save area sits right above the trampoline frame 'utp'
    cpu_full_state_t* sa = (cpu_full_state_t*)(((char*)utp) + sizeof(excpt_0_frame_t));
    excpt_frame_t* efp = (excpt_frame_t*)&sa->b.ef;
    const bool is_hw_excpt = excpt_frame_ishw(efp);
    const int ef_format = excpt_frame_getformat(efp);
    const int cpu_family = cpu_68k_family(g_sys_desc->cpu_subtype);
    const int cpu_code = (is_hw_excpt) ? excpt_frame_getvecnum(efp) : excpt_frame_getvecnum(efp) - CPU_VEC_SOFT_EXCPT;
    const bool is_f7_access_err = (cpu_family == CPU_FAMILY_68040 && cpu_code == CPU_VEC_BUS_ERR && ef_format == 7);
    const bool is_f4_access_err = (cpu_family == CPU_FAMILY_68060 && cpu_code == CPU_VEC_BUS_ERR && ef_format == 4);
    const bool is_nested = vcpu_is_handling_exception(vp);


    // Clear branch cache, in case of a branch prediction error. RTE right away
    // if this is the only problem. This works in user and supervisor mode and
    // also while the vcpu is running a user exception handler because we don't
    // touch the vcpu exception state in this case.
    if (is_f4_access_err && fslw_is_branch_pred_error(efp->u.f4_access_error.fslw)) {
        cpu_clear_branch_cache();

        if (is_only_branch_pred_error_060(efp)) {
            return 0;
        }
    }


    // The vcpu is now handling this exception
    vp->excpt_sa = sa;


    // Figure out which exception handler function to call
    excpt_handler_t eh = vp->excpt_handler;
    if (eh.func == NULL) {
        Process_GetExceptionHandler(vp->proc, &eh);
    }


    // Get the exception code
    vp->excpt_state.code = get_ecode(cpu_family, cpu_code, efp);
    vp->excpt_state.cpu_code = cpu_code;

    // Get the PC and fault address
    vp->excpt_state.sp = (void*)sa->b.usp;
    vp->excpt_state.pc = (void*)efp->pc;
    vp->excpt_state.fault_addr = (void*)get_fault_addr(cpu_family, efp);

    // MC68881/MC68882: most FP exceptions are reported when the next FP
    // instruction starts (pre-instruction exception, format $0 frame). The
    // stacked PC points to this next instruction and not the one that caused
    // the exception. The FPIAR holds the address of the faulted instruction
    // [MC68881/MC68882UM, p2-8]. Note that a format $9 (mid-instruction) frame
    // already has the right instruction address.
    if (is_hw_excpt && ef_format == 0
        && vp->excpt_state.code >= EXCPT_FLT_NAN && vp->excpt_state.code <= EXCPT_FLT_INEXACT) {
        const int fpu = cpu_68k_fpu(g_sys_desc->cpu_subtype);

        if ((fpu == CPU_FPU_68881 || fpu == CPU_FPU_68882) && sa->f.fsave[0] != 0) {
            vp->excpt_state.fault_addr = (void*)sa->f.fpiar;
        }
    }


    // Halt system, if:
    // - exception triggered by supervisor (kernel)
    // - ecode == -1 which means that this is a fatal exception (e.g. faulty hardware)
    // - 68040, cache push physical bus error [MC68040UM, p8-31 (250)]
    // - 68060, push buffer bus error [MC68060UM, p8-25 (257)]
    // - 68060, store buffer bus error [MC68060UM, p8-25 (257)]
    if (!excpt_frame_isuser(efp)
        || vp->excpt_state.code < 0
        || (is_f7_access_err && ssw7_is_cache_push_phys_error(efp->u.f7.ssw))
        || (is_f4_access_err && fslw_is_push_buffer_error(efp->u.f4_access_error.fslw))
        || (is_f4_access_err && fslw_is_store_buffer_error(efp->u.f4_access_error.fslw))) {
        _fatalException(sa);
        /* NOT REACHED */
    }

    // Terminate user process, if:
    // - nested exception
    // - no exception handler provided by user space
    // - 68060, an misaligned read-modify-write instruction [MC68060UM, p8-25 (257)]
    // Note that the FSLW doesn't tell us whether a write access error was caused
    // by a move whose destination overwrites its source operand. Its RW field
    // only tells us whether the access was a read, write or read-modify-write.
    if (is_nested
        || (is_f4_access_err && fslw_is_misaligned_rmw(efp->u.f4_access_error.fslw))
        || eh.func == NULL) {
        // double fault or no exception handler -> exit
        Process_Terminate(vp->proc, WAIT_REASON_EXCEPTION, vp->excpt_state.code);
        /* NOT REACHED */
    }


    if (is_hw_excpt) {
        // FP fsave frame may require some fix up
        if (vp->excpt_state.code >= EXCPT_FLT_NAN && vp->excpt_state.code <= EXCPT_FLT_INEXACT) {
            fp_fsave_fixup(vp);
        }
    }


    // Push the exception info on the user stack
    struct u_excpt_frame* uep = (struct u_excpt_frame*)usp_grow(sizeof(struct u_excpt_frame));
    uep->ei.code = vp->excpt_state.code;
    uep->ei.cpu_code = vp->excpt_state.cpu_code;
    uep->ei.sp = vp->excpt_state.sp;
    uep->ei.pc = vp->excpt_state.pc;
    uep->ei.fault_addr = vp->excpt_state.fault_addr;
    uep->ei_ptr = &uep->ei;
    uep->arg = eh.arg;
    uep->ret_addr = (void*)_excpt_return;


    // Update the u-trampoline with the exception function entry point
    utp->pc = (uintptr_t)eh.func;

    return 1;
}

// Returns the number of bytes of a MC68040 write-back. Returns 0 for a line.
static size_t wb_size_040(uint8_t wbs)
{
    switch (wbs7_get_size(wbs)) {
        case 0:     return 4;   // long word
        case 1:     return 1;   // byte
        case 2:     return 2;   // word
        default:    return 0;   // line
    }
}

// Performs a pending MC68040 WB2 or WB3 write-back. The data is register
// aligned: byte and word data are stored in the least significant byte and
// word of 'wbd' [MC68040UM, p8-27, Table 8-5]. Returns true on success and false
// if the write-back caused an access error.
static bool do_wb23_040(uint8_t wbs, uintptr_t wba, uint32_t wbd)
{
    const size_t nbytes = wb_size_040(wbs);

    if (nbytes == 0) {
        return false;   // MOVE16 is never reported in WB3 and WB2 MOVE16 data must not be written
    }
    return cpu_guarded_write((void*)wba, ((const uint8_t*)&wbd) + (4 - nbytes), nbytes) == 0;
}

// Performs a pending MC68040 WB1 write-back. WB1 is the faulted write access.
// Its data is memory aligned: each byte sits on the data bus lane that
// corresponds to its address, i.e. byte #i of the access is stored in byte
// lane ((wb1a + i) & 3) of WB1D [MC68040UM, p8-27, Table 8-5]. A MOVE16 (TT = 1)
// write stores the whole line in PD0 - PD3 and the line has to be written to
// the 16 byte aligned line address [MC68040UM, p8-29].
static bool do_wb1_040(excpt_frame_t* _Nonnull efp)
{
    const uint8_t wbs = efp->u.f7.wb1s;
    const uintptr_t wba = efp->u.f7.wb1a;

    if (wbs7_get_tt(wbs) == 1) {
        const uint32_t line[4] = {
            efp->u.f7.wb1d_pd0, efp->u.f7.pd1, efp->u.f7.pd2, efp->u.f7.pd3
        };

        return cpu_guarded_write((void*)(wba & ~(uintptr_t)15), line, sizeof(line)) == 0;
    }
    else {
        const uint32_t wbd = efp->u.f7.wb1d_pd0;
        const uint8_t* lanes = (const uint8_t*)&wbd;
        const size_t nbytes = wb_size_040(wbs);
        uint8_t buf[4];

        if (nbytes == 0) {
            return false;
        }
        for (size_t i = 0; i < nbytes; i++) {
            buf[i] = lanes[(wba + i) & 3];
        }
        return cpu_guarded_write((void*)wba, buf, nbytes) == 0;
    }
}

// The MC68040 doesn't perform the pending write-backs stored in a format $7
// frame when it executes the RTE. The exception handler has to complete them
// in the order WB1, WB2, WB3 [MC68040UM, p8-29]. A WB2 that belongs to a MOVE16
// (TT = 1) must not be written [MC68040UM, p8-31, Table 8-6, note d]. We stop
// at the first write-back that fails to keep the stores in order. A failed
// write-back is dropped since the access can not be completed. Note that cache
// push faults never get here because they are treated as fatal.
static void do_writebacks_040(excpt_frame_t* _Nonnull efp)
{
    bool ok = true;

    if (wbs7_is_valid(efp->u.f7.wb1s)) {
        ok = do_wb1_040(efp);
        efp->u.f7.wb1s &= ~WBS7_V;
    }

    if (wbs7_is_valid(efp->u.f7.wb2s)) {
        if (ok && wbs7_get_tt(efp->u.f7.wb2s) == 0) {
            ok = do_wb23_040(efp->u.f7.wb2s, efp->u.f7.wb2a, efp->u.f7.wb2d);
        }
        efp->u.f7.wb2s &= ~WBS7_V;
    }

    if (wbs7_is_valid(efp->u.f7.wb3s)) {
        if (ok) {
            (void)do_wb23_040(efp->u.f7.wb3s, efp->u.f7.wb3a, efp->u.f7.wb3d);
        }
        efp->u.f7.wb3s &= ~WBS7_V;
    }
}

// Completes the faulted data bus cycle of a MC68020/MC68030 format $A or $B
// bus fault frame in software, so that the RTE doesn't rerun it and fault
// again. A write is done with the data from the data output buffer. A read
// stores the data in the data input buffer (long frame only). Byte, word and
// 3-byte operands are right justified in these buffers. A bus cycle that fails
// again is dropped. The DF bit is cleared in any case [MC68020UM, p6-24].
// Returns false if the fault can not be completed: an instruction stream fault,
// an address error or a read-modify-write cycle (would require emulating the
// whole TAS, CAS or CAS2 instruction).
static bool complete_bus_fault_020(excpt_frame_t* _Nonnull efp, int cpu_code)
{
    const int ef_format = excpt_frame_getformat(efp);
    const uint16_t ssw = efp->u.fa.ssw;

    if (cpu_code == CPU_VEC_ADR_ERR || (ssw & (SSWAB_FC | SSWAB_FB)) != 0) {
        return false;
    }
    if (!sswab_is_datafault(ssw)) {
        return true;
    }
    if ((ssw & SSWAB_RM) == SSWAB_RM) {
        return false;
    }

    size_t nbytes;
    switch (sswab_get_size(ssw)) {
        case 0:     nbytes = 4; break;  // long word
        case 1:     nbytes = 1; break;  // byte
        case 2:     nbytes = 2; break;  // word
        default:    nbytes = 3; break;  // 3 bytes
    }

    void* fa = (void*)efp->u.fa.dataCycleFaultAddress;
    if ((ssw & SSWAB_RW) == SSWAB_RW) {
        if (ef_format != 0xB) {
            return false;   // read faults always produce a long frame
        }
        uint32_t dib = efp->u.fb.dataInputBuffer;
        (void)cpu_guarded_read(fa, ((uint8_t*)&dib) + (4 - nbytes), nbytes);
        efp->u.fb.dataInputBuffer = dib;
    }
    else {
        const uint32_t dob = efp->u.fa.dataOutputBuffer;
        (void)cpu_guarded_write(fa, ((const uint8_t*)&dob) + (4 - nbytes), nbytes);
    }
    efp->u.fa.ssw &= ~SSWAB_DF;

    return true;
}

void cpu_exception_return(struct vcpu* _Nonnull vp, int excpt_hand_ret)
{
    const int ecode = vp->excpt_state.code;

    // This vcpu is no longer processing an exception
    vp->excpt_state.code = 0;


    if (excpt_hand_ret != EXCPT_CONTINUE_EXECUTION) {
        Process_Terminate(vp->proc, WAIT_REASON_EXCEPTION, ecode);
        /* NOT REACHED */
    }


    excpt_frame_t* efp = (excpt_frame_t*)&vp->excpt_sa->b.ef;
    const int ef_format = excpt_frame_getformat(efp);

    // The user exception handler may have changed the PC with vcpu_set_state().
    // This updates the PC in the exception frame. Compare with the PC at the
    // time of the exception
    const bool is_pc_changed = (efp->pc != (uintptr_t)vp->excpt_state.pc);


    // Complete the stores that were pending when a MC68040 access error happened
    if (cpu_68k_family(g_sys_desc->cpu_subtype) == CPU_FAMILY_68040 && ef_format == 7) {
        do_writebacks_040(efp);
    }

    // MC68020/MC68030: the RTE of a bus fault frame reruns the faulted bus
    // cycle. Complete it in software if we continue at the same PC. Terminate
    // the process if that's not possible because it would just fault again.
    if ((ef_format == 0xA || ef_format == 0xB) && !is_pc_changed) {
        if (!complete_bus_fault_020(efp, vp->excpt_state.cpu_code)) {
            Process_Terminate(vp->proc, WAIT_REASON_EXCEPTION, ecode);
            /* NOT REACHED */
        }
    }

    // Continuing at the same PC is not possible in these cases because the CPU
    // would just take the same exception again:
    // - MC68040, MC68060: address error. The stacked PC points to the instruction
    //   that caused the address error [MC68060UM, p8-7]
    // - MC68060: access error. The 68060 is a restart machine and the RTE
    //   restarts the faulted instruction [MC68060UM, p8-21, p8-25]. Note that
    //   a branch prediction error that is the only error never gets here
    if (!is_pc_changed && excpt_frame_ishw(efp)) {
        const int vecnum = excpt_frame_getvecnum(efp);

        if ((ef_format == 2 && vecnum == CPU_VEC_ADR_ERR)
            || (ef_format == 4 && vecnum == CPU_VEC_BUS_ERR)) {
            Process_Terminate(vp->proc, WAIT_REASON_EXCEPTION, ecode);
            /* NOT REACHED */
        }
    }


    struct u_excpt_frame_ret* usp = (struct u_excpt_frame_ret*)usp_get();

    // Pop the exception info off the user stack. Note that the return address
    // was already taken off by the CPU before we came here
    usp_shrink(sizeof(struct u_excpt_frame_ret));


    // Check whether the user program has changed the PC at which we should continue.
    // If it has then we need to replace the original exception frame with a type
    // $0 frame to ensure that the CPU won't restart the originally interrupted
    // instruction. E.g. page faults generate a type $4 or $7 frame which, if we
    // would RTE that frame type, would cause the CPU to restart the interrupted
    // instruction. We don't want that so we dismiss the existing exception frame
    // and we replace it with a simple $0 frame.
    // Only frames of format $4 and up need this (RTE restarts or continues the
    // faulted instruction: $4, $7, $9, $A, $B). These frames are at least 16
    // bytes big. RTE of a $0, $1, $2 or $3 frame simply continues at the PC
    // stored in the frame.
    if (is_pc_changed && ef_format >= 4) {
        const int8_t frm_siz = g_excpt_frame_size[ef_format];

        if (frm_siz >= 16) {
            const uint32_t* src_p = (const uint32_t*)&vp->excpt_sa->b.ef;
            uint32_t* dst_p = (uint32_t*)((char*)src_p + frm_siz - 8);
            const uint32_t sr_pchi = src_p[0];
            const uint32_t pclo_fv = src_p[1];

            // We want to dismiss the original exception frame and replace it with a
            // type $0 frame:
            // - copy the type $0 portion of the original frame to the last 8 bytes
            //   of the original frame and change its format to $0. The two
            //   don't overlap because the original frame is at least 16 bytes big
            // - replace the pc field in the original exception frame $0 portion with the number of bytes to pop from the stack
            // - set the lsb in the original frame version word to 1 to mark this frame as special
            // Note that a M68K CPU will never set the lsb in the frame version word.
            dst_p[0] = sr_pchi;
            dst_p[1] = pclo_fv & 0xffff0fff;

            vp->excpt_sa->b.ef.pc = frm_siz - 8;
            vp->excpt_sa->b.ef.fv |= 0x01;
        }
    }
}
