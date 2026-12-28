; SPDX-License-Identifier: MIT
;
; Copyright (c) 2021 Dietmar Planitzer
;

;
; Trap, exception and interrupt handlers.
;

    include "cpu.i"
    include "lowmem.i"
    include <hal/errno.i>

    xref _Reset
    xref _OnReset
    xref _OnBoot
    xref __sys_entry
    xref _cpu_exception
    xref _cpu_exception_return
    xref _cpu_halt

    xref __irq_level_1
    xref __irq_level_2
    xref __irq_level_3
    xref __irq_level_4
    xref __irq_level_5
    xref __irq_level_6
    xref __irq_uninitialized
    xref __irq_spurious
    xref __irq_level_7

    xref _g_sched
    xref _g_fsave_format_offset
    xref __syscall_handler

    xref __line_a_exception
    xref __aline_fault
    xref __aline_ops_start
    xref __aline_ops_end


    xdef _cpu_vector_table
    xdef __cpu_exception
    xdef __excpt_return

    xdef _sig_urgent
    xdef _sig_urgent_end



; Kernel cpu vector table for 68k CPUs
_cpu_vector_table:
    dc.l RESET_STACK_BASE               ; 00, Reset SSP
    dc.l _Reset                         ; 01, Reset PC
    dc.l __cpu_bus_error                ; 02, Bus error / Access fault
    dc.l __cpu_exception                ; 03, Address error
    dc.l __cpu_exception                ; 04, Illegal Instruction
    dc.l __cpu_exception                ; 05, Zero Divide
    dc.l __cpu_exception                ; 06, CHK, CHK2 Instruction
    dc.l __cpu_exception                ; 07, cpTRAPcc, TRAPcc, TRAPV Instructions
    dc.l __cpu_exception                ; 08, Privilege Violation
    dc.l __cpu_exception                ; 09, Trace
    dc.l __line_a_exception             ; 10, Line 1010 Emulator (Unimplemented A-Line Opcode)
    dc.l __cpu_exception                ; 11, Line 1111 Emulator (Unimplemented F-Line Opcode) / Floating-Point Unimplemented Instruction / Floating-Point Disabled
    dc.l __cpu_exception                ; 12, Emulator Interrupt (68060)
    dc.l __cpu_exception                ; 13, Coprocessor Protocol Violation (68020 / 68030)
    dc.l __cpu_exception                ; 14, Format Error
    dc.l __irq_uninitialized            ; 15, Uninitialized Interrupt Vector
    dc.l __cpu_exception                ; 16, Reserved
    dc.l __cpu_exception                ; 17, Reserved
    dc.l __cpu_exception                ; 18, Reserved
    dc.l __cpu_exception                ; 19, Reserved
    dc.l __cpu_exception                ; 20, Reserved
    dc.l __cpu_exception                ; 21, Reserved
    dc.l __cpu_exception                ; 22, Reserved
    dc.l __cpu_exception                ; 23, Reserved
    dc.l __irq_spurious                 ; 24, Spurious Interrupt
    dc.l __irq_level_1                  ; 25, Level 1 (Soft-IRQ, Disk, Serial port)
    dc.l __irq_level_2                  ; 26, Level 2 (External INT2, CIAA)
    dc.l __irq_level_3                  ; 27, Level 3 (Blitter, VBL, Copper)
    dc.l __irq_level_4                  ; 28, Level 4 (Audio)
    dc.l __irq_level_5                  ; 29, Level 5 (Disk, Serial port)
    dc.l __irq_level_6                  ; 30, Level 6 (External INT6, CIAB)
    dc.l __irq_level_7                  ; 31, Level 7 (NMI - Unused)
    dc.l __sys_entry                    ; 32, Trap #0 <- _syscall()
    dc.l __cpu_exception_return         ; 33, Trap #1 <- _excpt_return()
    dc.l __cpu_exception_raise          ; 34, Trap #2 <- _excpt_raise()
    dc.l __cpu_exception                ; 35, Trap #3 -> breakpoint trigger
    dc.l __sig_urgent_entry             ; 36, Trap #4 <- sig_urgent()
    dc.l __cpu_exception                ; 37, Trap #5
    dc.l __cpu_exception                ; 38, Trap #6
    dc.l __cpu_exception                ; 39, Trap #7
    dc.l __cpu_exception                ; 40, Trap #8
    dc.l __cpu_exception                ; 41, Trap #9
    dc.l __cpu_exception                ; 42, Trap #10
    dc.l __cpu_exception                ; 43, Trap #11
    dc.l __cpu_exception                ; 44, Trap #12
    dc.l __cpu_exception                ; 45, Trap #13
    dc.l __cpu_exception                ; 46, Trap #14
    dc.l __cpu_exception                ; 47, Trap #15
    dc.l __cpu_exception                ; 48, FPCP Branch or Set on Unordered Condition
    dc.l __cpu_exception                ; 49, FPCP Inexact Result
    dc.l __cpu_exception                ; 50, FPCP Divide by Zero
    dc.l __cpu_exception                ; 51, FPCP Underflow
    dc.l __cpu_exception                ; 52, FPCP Operand Error
    dc.l __cpu_exception                ; 53, FPCP Overflow
    dc.l __cpu_exception                ; 54, FPCP Signaling NAN
    dc.l __cpu_exception                ; 55, FPCP Unimplemented Data Type (68040+)
    dc.l __cpu_exception                ; 56, PMMU Configuration Error (68851 / 68030)
    dc.l __cpu_exception                ; 57, PMMU Illegal Operation Error (68851)
    dc.l __cpu_exception                ; 58, PMMU Access Level Violation Error (68851)
    dc.l __cpu_exception                ; 59, Reserved
    dc.l __cpu_exception                ; 60, Unimplemented Effective Address (68060)
    dc.l __cpu_exception                ; 61, Unimplemented Integer Instruction (68060); (will be set to __cpu_unimpl_integer_060 on 68060 systems)
    dc.l __cpu_exception                ; 62, Reserved
    dc.l __cpu_exception                ; 63, Reserved
    dcb.l 192, __cpu_exception          ; 64, User-Defined Vectors (192)


;-------------------------------------------------------------------------------
; Bus error / access fault handler
; A bus error that a Line A operation (see aline.s) triggered in supervisor mode
; while accessing user memory is handed to __aline_fault, which turns it into a
; user space exception. Everything else goes to the regular exception handler.
__cpu_bus_error:
    btst    #5, (sp)                    ; S bit of the stacked SR
    beq     __cpu_exception             ; user mode
    cmp.l   #__aline_ops_start, 2(sp)
    blo     __cpu_exception
    cmp.l   #__aline_ops_end, 2(sp)
    bhs     __cpu_exception
    bra     __aline_fault


;-------------------------------------------------------------------------------
; Invokes the cpu_exception(vcpu_t _Nonnull vp, excpt_0_frame_t* _Nonnull utp) function.
; See 68020UM, p6-27
; Note that cpu_exception() sets vp->excpt_sa to the save area (utp + 8) unless
; it returns right away (68060 branch prediction error).
__cpu_exception:
    SAVE_CPU_STATE
    GET_CURRENT_VP a0
    SAVE_FPU_STATE a0

    ; Push a null RTE frame which will be used as a trampoline to invoke the user space exception handler
    move.l  #0, -(sp)
    move.l  #0, -(sp)

    move.l  sp, -(sp)
    move.l  a0, -(sp)
    jsr     _cpu_exception
    addq.l  #8, sp

    ; Check whether we should return immediately without invoking the user space
    ; exception handler or not
    tst.b   d0
    beq.s   .1
    rte         ; invokes the user space exception handler

.1:
    ; Unwind and just RTE to the original code. Pop the trampoline frame and
    ; leave vp_excpt_sa alone since cpu_exception() didn't change it
    addq.l  #8, sp
    GET_CURRENT_VP a0
    bra     __cpu_exception_resume


;-------------------------------------------------------------------------------
; Invoked by excpt_return() from user space. Returns from a user space exception
; handler. It does this by popping its RTE frame to expose the RTE frame from
; the original __cpu_exception() call. It then RTEs through this RTE frame.
;
; Stack at this point:
; __cpu_exception_return RTE frame
; cpu_full_state_t
; original __cpu_exception RTE frame
;
; Registers at this point:
; d0 -> 0 if exception was handled; -1 if we should terminate the user process
;
; Note that it is safe here to trash the CPU registers because we're going to
; restore the original register set anyway before we use RTE to go back to the
; point where we were running before we hit the CPU exception.
__cpu_exception_return:
    GET_CURRENT_VP a0

    ; The exception save area must sit right above the trap #1 frame. This is
    ; not the case if the vcpu isn't running a user space exception handler
    ; (vp_excpt_sa == 0) or if trap #1 was used outside of excpt_return().
    lea     8(sp), a1
    cmp.l   vp_excpt_sa(a0), a1
    bne     __cpu_exception_return_inval

    move.l  d0, -(sp)
    move.l  a0, -(sp)
    jsr     _cpu_exception_return

    ; pop 8 bytes of args + 8 bytes of the __cpu_exception_return RTE frame 
    add.l  #(8 + 8), sp
    ; fall through

__cpu_exception_return_imm:
    GET_CURRENT_VP a0
    move.l  #0, vp_excpt_sa(a0)

__cpu_exception_resume:         ; expects the current vp pointer in a0
    RESTORE_FPU_STATE a0
    RESTORE_CPU_STATE

    btst.b  #0, 7(sp)           ; check whether we need to dismiss the original excpt frame because it got replaced by a type $0 frame
    beq.s   .1
    add.l   2(sp), sp           ; pop the number of bytes stored in excpt_frame_$0.pc
.1:
    ; Return through the __cpu_exception RTE frame
    rte

__cpu_exception_return_inval:   ; expects the current vp pointer in a0
    ; Not returning from an exception handler. Return -EINVAL to the caller
    moveq.l #-EINVAL, d0
    rte


;-------------------------------------------------------------------------------
; void excpt_return(void)
; NOTE: must preserve d0
__excpt_return:
    trap    #1
    ; NOT REACHED


;-------------------------------------------------------------------------------
; int excpt_raise(int cpu_code, void* _Nullable fault_addr) [trap]
; Synchronously raise a CPU exception. This function is invoked with an 8 byte
; type $0 frame on the stack. It converts the $0 frame to a $2 frame so that we
; can store the fault address in the frame. Additionally it changes the vector
; number from trap#2 to 256 + cpu_code.
; Returns the same way as a system call: d0 is 0 if the exception was raised and the
; exception handler has decided to continue. It is -EINVAL and d1 is the user space
; data pointer of the vcpu if the CPU code isn't valid.
;
__cpu_exception_raise:
    cargs   cer_cpu_code.l, cer_faddr.l

    movec.l usp, a1
    move.l  cer_cpu_code(a1), d0
    cmp.l   #2, d0
    blt.s   .1
    cmp.l   #66, d0
    bgt.s   .1
    lea     .valid_codes(pc), a0
    tst.b   (a0, d0.l)
    beq.s   .1

    add.l   #256, d0      ; mark the exception as triggered by _cpu_exception_raise()
    lsl.w   #2, d0
    or.w    #$2000, d0      ; changed format from $0 to $2
    move.w  d0, 6(sp)       ; replace $2.format_offset with (256 + cpu_code) << 2

    move.l  0(sp), d0       ; save the two $0 frame long words
    move.l  4(sp), d1

    subq.l  #4, sp          ; make room for a $2 frame based on the already existing $0 frame

    move.l  cer_faddr(a1), a0
    move.l  a0, 8(sp)       ; copy the fault addr into the $2 addr slot
    move.l  d1, 4(sp)       ; copy the two $0 frame words back into the $2 frame
    move.l  d0, 0(sp)

    moveq.l #0, d0          ; the result if the exception handler continues execution
    moveq.l #0, d1

    bra     __cpu_exception

.1:
    GET_CURRENT_VP a1
    move.l  vp_udata(a1), d1
    moveq.l #-EINVAL, d0
    rte

; CPU codes that excpt_raise() accepts: 1 if get_ecode() (cpu_excpt.c) maps the
; code to an exception; 0 if it would treat it as fatal (halts the machine).
; Keep in sync with get_ecode().
.valid_codes:
    dc.b    0, 0, 1, 1, 1, 1, 1, 1     ;  0 -  7
    dc.b    1, 1, 1, 1, 1, 0, 0, 0     ;  8 - 15
    dc.b    0, 0, 0, 0, 0, 0, 0, 0     ; 16 - 23
    dc.b    0, 0, 0, 0, 0, 0, 0, 0     ; 24 - 31
    dc.b    1, 1, 1, 1, 1, 1, 1, 1     ; 32 - 39
    dc.b    1, 1, 1, 1, 1, 1, 1, 1     ; 40 - 47
    dc.b    1, 1, 1, 1, 1, 1, 1, 1     ; 48 - 55
    dc.b    0, 0, 1, 0, 1, 1, 0, 0     ; 56 - 63
    dc.b    1, 1, 1                    ; 64 - 66
    align 2


;-------------------------------------------------------------------------------
; System call entry point.
;
; NOTE: you are expected to use the _syscall() function to invoke a system call.
; You should not use a trap instruction.
;
; Layout of the user stack when using _syscall():
;
; Arguments are pushed from right to left on the stack. The left-most argument
; is the system call number. The system call result is returned in d0: a value < 0
; is a negated error code and a value >= 0 means success. d1 is the user space data
; pointer of the vcpu if the system call has failed.
;
;
; INTERNAL
;
; Layout of the user stack when using trap #0:
;
; Arguments are pushed from right to left on the stack. The left-most argument
; is a 32bit dummy word. The dummy word is the return address of the _syscall()
; function.
;
; argN
; ...
; arg0
; system call number
; dummy long word / _syscall() return address
; ##### <--- usp
;
__sys_entry:
    inline
        SAVE_CPU_STATE

        GET_CURRENT_VP a1
        move.l  sp, vp_syscall_sa(a1)

        ; Invoke the system call handler. This function writes its function
        ; result to the system call save area
        movec.l usp, a0
        move.l  a0, -(sp)
        move.l  a1, -(sp)
        jsr     __syscall_handler
        addq.l  #8, sp

        RESTORE_CPU_STATE

        rte
    einline


;-------------------------------------------------------------------------------
; Entry point for the sig_urgent() trap. Invokes the sig_urgent() system call. The
; system call arguments are on the kernel stack because sig_urgent() must not
; change any user registers to pass them to us.
__sig_urgent_entry:
    inline
        SAVE_CPU_STATE

        GET_CURRENT_VP a1
        move.l  sp, vp_syscall_sa(a1)

        ; Push a syscall_args_t
        move.l  #61, -(sp)          ; SC_sig_urgent. Checked in syscalls.c
        subq.l  #4, sp

        ; sig_urgent() has no result. So this leaves the saved registers alone
        move.l  sp, -(sp)
        move.l  a1, -(sp)
        jsr     __syscall_handler
        add.l   #(8 + 8), sp

        RESTORE_CPU_STATE

        rte
    einline


;-------------------------------------------------------------------------------
; void sig_urgent(void)
; void sig_urgent_end(void)
; The kernel injects a call to this function between two arbitrary user space
; instructions. It must not change any register and it must not change the
; condition codes either.
_sig_urgent:
    trap    #4
    rts
_sig_urgent_end:
    nop
