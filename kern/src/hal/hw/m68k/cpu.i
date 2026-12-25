; SPDX-License-Identifier: MIT
;
; Copyright (c) 2021 Dietmar Planitzer
;

        ifnd CPU_I
CPU_I    set 1


; CPU family
CPU_FAMILY_68000    equ 1
CPU_FAMILY_68010    equ 2
CPU_FAMILY_68020    equ 3
CPU_FAMILY_68030    equ 4
CPU_FAMILY_68040    equ 5
CPU_FAMILY_68060    equ 6

CPU_STATE_SIZE  equ 4 + 8*4 + 7*4


; FPU subtypes
CPU_FPU_NONE        equ 0
CPU_FPU_68881       equ 1
CPU_FPU_68882       equ 2
CPU_FPU_68040       equ 3
CPU_FPU_68060       equ 4

FPU_USER_STATE_SIZE equ 108
FPU_MAX_FSAVE_SIZE  equ 216


; 68020, 68030 CACR
CACR020_EI_BIT      equ 0
CACR020_CI_BIT      equ 3

; 68040, 68060 CACR (EDC and EIC); 68060 CACR (all others)
CACR_EDC_BIT        equ 31
CACR_NAD_BIT        equ 30
CACR_ESP_BIT        equ 29
CACR_DPI_BIT        equ 28
CACR_FOC_BIT        equ 27
CACR_EBC_BIT        equ 23
CACR_CABC_BIT       equ 22
CACR_CUBC_BIT       equ 21
CACR_EIC_BIT        equ 15
CACR_NAI_BIT        equ 14
CACR_FIC_BIT        equ 13


;-------------------------------------------------------------------------------
; Macros to enable / disable preemption by the virtual processor scheduler
;
; Usage:
;
; DISABLE_PREEMPTION d7
; < do stuff>
; RESTORE_PREEMPTION d7
;

; Moves the PC of an interrupted user atomic operation back to the start of the
; operation if the operation was interrupted before it has written its result. See
; atomic_user.s. An interrupt handler must do this before it does anything that may
; look at the PC, let another virtual processor run or inject a call into the
; interrupted virtual processor.
; \1: offset from the stack pointer to the saved PC in the exception frame
; Trashes d0, d1 and a1.
URAS_SLOT_SIZE      equ 32
URAS_COMMIT_OFFSET  equ URAS_SLOT_SIZE - 2
URAS_SLOT_COUNT     equ 7

    macro RESTART_USER_ATOMIC
    move.l  \1(sp), d0
    sub.l   #__uras_start, d0
    cmp.l   #URAS_SLOT_COUNT * URAS_SLOT_SIZE, d0
    bhs.s   .\@done
    moveq.l #URAS_SLOT_SIZE - 1, d1
    and.l   d0, d1                      ; d1 := offset of the interrupted instruction in its slot
    sub.l   d1, d0
    lea     __uras_start, a1
    add.l   d0, a1                      ; a1 := start of the slot
    cmp.w   URAS_COMMIT_OFFSET(a1), d1
    bhi.s   .\@done                     ; the write was already executed
    move.l  a1, \1(sp)
.\@done:
    endm


; Disable context switches triggered by preemption (IRQs and quantum interrupts).
; This will stop IRQs from being serviced which turns off scheduling and context
; switching in interrupt contexts until they are reenabled.
; Returns the previous state of the status register.
    macro DISABLE_PREEMPTION
    move.w  sr, \1
    or.w    #$0700, sr
    endm

; Sets the current preemption state based on the saved state in a register
    macro RESTORE_PREEMPTION
    move.w  \1, sr
    endm


;-------------------------------------------------------------------------------
; Macros to enable / disable interrupt handling by the interrupt controller
;
; Usage:
;
; DISABLE_INTERRUPTS d7
; < do stuff>
; RESTORE_INTERRUPTS d7
;
; NOTE: These macros are functionality-wise a super set of the DISABLE_PREEMPTION
; and RESTORE_PREEMPTION macros because they disable ALL interrupts including
; those which do not cause preemptions. The preemption macros only disable
; interrupts which may trigger a preemption.

; Disable interrupt handling.
; Returns the previous state of the status register.
    macro DISABLE_INTERRUPTS
    move.w  sr, \1
    or.w    #$0700, sr
    endm

; Sets the current interrupt handling state based on the saved state in a register
    macro RESTORE_INTERRUPTS
    move.w  \1, sr
    endm

; Disable interrupt handling and saves the previous SR on the stack.
    macro DISABLE_INTERRUPTS_SP
    move.w  sr, -(sp)
    or.w    #$0700, sr
    endm

; Sets the current interrupt handling state based on the saved SR from the stack
    macro RESTORE_INTERRUPTS_SP
    move.w  (sp)+, sr
    endm



; Macro to store a pointer to the currently running virtual processor in the
; provided register
    macro GET_CURRENT_VP
    move.l  _g_sched, \1
    move.l  sched_running(\1), \1
    endm


;-------------------------------------------------------------------------------
; Context save/restore macros
;

    macro SAVE_CPU_STATE
    movem.l d0 - d7 / a0 - a6, -(sp)
    movec.l usp, a1         ; save the user stack pointer
    move.l  a1, -(sp)
    endm


    macro RESTORE_CPU_STATE
    move.l  (sp)+, a1       ; restore the user stack pointer
    movec.l a1, usp         ; 68060 errata, I11
    movem.l (sp)+, d0 - d7 / a0 - a6
    endm


    ; Saves the FPU state. Takes a register which stores a pointer to the vcpu
    ; whose's state should be saved. Trashes d0.
    ; Note that the byte at offset _g_fsave_format_offset in the fsave frame is
    ; 0 for a NULL frame: byte 0 (version) on the 68881/68882/68040 and byte 2
    ; (frame format) on the 68060. Byte 0 of a 68060 frame holds the operand
    ; exponent which is usually 0 in an IDLE frame.
    macro SAVE_FPU_STATE \1
    btst    #VP_FLAG_HAS_FPU_BIT, vp_flags(\1)
    bne.s   .sav_fpu_1\@
    sub.l   #(FPU_MAX_FSAVE_SIZE + FPU_USER_STATE_SIZE), sp
    bra.s   .sav_fpu_3\@

    ; save the FPU state. Note that the 68060 fmovem.l instruction does not
    ; support moving > 1 register at a time
.sav_fpu_1\@:
    sub.l       #FPU_MAX_FSAVE_SIZE, sp
    fsave       (sp)
    move.l      _g_fsave_format_offset, d0
    tst.b       (sp, d0.l)
    bne.s       .sav_fpu_2\@
    sub.l       #FPU_USER_STATE_SIZE, sp
    bra.s       .sav_fpu_3\@
.sav_fpu_2\@:
    fmovem      fp0 - fp7, -(sp)
    fmovem.l    fpcr, -(sp)
    fmovem.l    fpsr, -(sp)
    fmovem.l    fpiar, -(sp)

.sav_fpu_3\@:
    endm


    ; Restores the FPU state. Takes a register which stores a pointer to the vcpu
    ; whose's state should be restored. Trashes d0.
    macro RESTORE_FPU_STATE \1
    ; check whether we should restore the FPU state
    btst    #VP_FLAG_HAS_FPU_BIT, vp_flags(\1)
    bne.s   .rest_fpu_4\@
    add.l   #(FPU_MAX_FSAVE_SIZE + FPU_USER_STATE_SIZE), sp
    bra.s   .rest_fpu_7\@

    ; restore the FPU state. Note that the 68060 fmovem.l instruction does not
    ; support moving > 1 register at a time
.rest_fpu_4\@:
    move.l      _g_fsave_format_offset, d0
    tst.b       FPU_USER_STATE_SIZE(sp, d0.l)
    bne.s       .rest_fpu_5\@
    add.l       #FPU_USER_STATE_SIZE, sp
    bra.s       .rest_fpu_6\@
.rest_fpu_5\@:
    fmovem.l    (sp)+, fpiar
    fmovem.l    (sp)+, fpsr
    fmovem.l    (sp)+, fpcr
    fmovem      (sp)+, fp0 - fp7

.rest_fpu_6\@:
    frestore    (sp)
    add.l       #FPU_MAX_FSAVE_SIZE, sp

.rest_fpu_7\@:
    endm
    
        endif ; CPU_I
