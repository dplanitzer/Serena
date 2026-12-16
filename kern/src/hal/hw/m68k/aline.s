;
;  aline.s
;  kernel
;
;  Created by Dietmar Planitzer on 12/15/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;


;
; Line A exception handler. Implements the atomic operations which user space
; invokes with the $Axxx instructions defined in <machine/m68k/kei.i>.
;

    include "cpu.i"
    include <machine/m68k/kei.i>

    xref __cpu_exception

    xdef __line_a_exception
    xdef __aline_fault
    xdef __aline_ops_start
    xdef __aline_ops_end


; MC68060UM, p8-25 (257): push buffer error, store buffer error, branch prediction error
FSLW_UNRECOV_MASK   equ (1 << 14) | (1 << 13) | (1 << 2)

; Format $2 frame, vector number CPU_VEC_SOFT_EXCPT (256) + CPU_VEC_BUS_ERR (2)
ALINE_FAULT_FV      equ $2000 | ((256 + 2) << 2)


;-------------------------------------------------------------------------------
; Line A exception handler
; Calls the operation selected by the $Axxx instruction as a subroutine. The
; operations take their arguments in d1/a0/a1 and return their result in d0.
;
; Stack layout while an operation runs (see __aline_fault):
; SR saved by DISABLE_INTERRUPTS_SP     <--- sp
; return address into __line_a_exception
; saved d2/a2
; Line A exception frame (format $0)
__line_a_exception:
    movem.l d2/a2, -(sp)
    move.l  10(sp), a2              ; load PC pointing to the $Axxx instruction
    move.w  (a2), d2                ; load the $Axxx instruction
    and.w   #$0fff, d2
    cmp.w   #ATOMIC_INSTR_LAST, d2
    bgt.s   .not_a_line_a_exception
    lea     __aline_table(pc, d2.w*4), a2
    move.l  (a2), a2                ; avoid using double indirect memory addressing modes because of the 68060 errata I16
    jsr     (a2)
    addq.l  #2, 10(sp)              ; move PC past the $Axxx instruction
    movem.l (sp)+, d2/a2
    rte

.not_a_line_a_exception:
    movem.l (sp)+, d2/a2
    bra     __cpu_exception

__aline_table:
    dc.l    __aline_atomic_int_exchange
    dc.l    __aline_atomic_int_compare_exchange_strong
    dc.l    __aline_atomic_int_fetch_add
    dc.l    __aline_atomic_int_fetch_sub
    dc.l    __aline_atomic_int_fetch_or
    dc.l    __aline_atomic_int_fetch_xor
    dc.l    __aline_atomic_int_fetch_and
    dc.l    __aline_rc_release


;-------------------------------------------------------------------------------
; Line A operations
; These operations access user space memory in supervisor mode. A bus error
; inside of [__aline_ops_start, __aline_ops_end) is turned into a user space
; exception by __aline_fault. Therefore:
; - this range must only contain the Line A operations
; - an operation must not access memory before it has executed
;   DISABLE_INTERRUPTS_SP and it must not access memory on the stack other than
;   through DISABLE_INTERRUPTS_SP / RESTORE_INTERRUPTS_SP
; - an operation must not change d1, a0 or a1, so that the $Axxx instruction can
;   be restarted after a fault
; Note that read-modify-write instructions are not supported by the Amiga hardware.
; See this discussion thread: https://eab.abime.net/showthread.php?t=58493
__aline_ops_start:

; int atomic_int_exchange(volatile atomic_int* _Nonnull p{a0}, int val{d1})
__aline_atomic_int_exchange:
    DISABLE_INTERRUPTS_SP
    move.l  (a0), d0
    move.l  d1, (a0)
    RESTORE_INTERRUPTS_SP
    rts

; bool atomic_int_compare_exchange_strong(volatile atomic_int* _Nonnull p{a0}, int* _Nonnull expected{a1}, int desired{d1})
__aline_atomic_int_compare_exchange_strong:
    DISABLE_INTERRUPTS_SP
    move.l  (a0), d0
    cmp.l   (a1), d0
    bne.s   .not_same
    move.l  d1, (a0)
    moveq.l #1, d0
    bra.s   .done
.not_same:
    move.l  d0, (a1)
    moveq.l #0, d0
.done:
    RESTORE_INTERRUPTS_SP
    rts

; int atomic_int_fetch_add(volatile atomic_int* _Nonnull p{a0}, int op{d1})
__aline_atomic_int_fetch_add:
    DISABLE_INTERRUPTS_SP
    move.l  (a0), d0
    add.l   d1, (a0)
    RESTORE_INTERRUPTS_SP
    rts

; int atomic_int_fetch_sub(volatile atomic_int* _Nonnull p{a0}, int op{d1})
__aline_atomic_int_fetch_sub:
    DISABLE_INTERRUPTS_SP
    move.l  (a0), d0
    sub.l   d1, (a0)
    RESTORE_INTERRUPTS_SP
    rts

; int atomic_int_fetch_or(volatile atomic_int* _Nonnull p{a0}, int op{d1})
__aline_atomic_int_fetch_or:
    DISABLE_INTERRUPTS_SP
    move.l  (a0), d0
    or.l    d1, (a0)
    RESTORE_INTERRUPTS_SP
    rts

; int atomic_int_fetch_xor(volatile atomic_int* _Nonnull p{a0}, int op{d1})
__aline_atomic_int_fetch_xor:
    DISABLE_INTERRUPTS_SP
    move.l  (a0), d0
    eor.l   d1, (a0)
    RESTORE_INTERRUPTS_SP
    rts

; int atomic_int_fetch_and(volatile atomic_int* _Nonnull p{a0}, int op{d1})
__aline_atomic_int_fetch_and:
    DISABLE_INTERRUPTS_SP
    move.l  (a0), d0
    and.l   d1, (a0)
    RESTORE_INTERRUPTS_SP
    rts

; bool rc_release(volatile ref_count_t* _Nonnull rc{a0})
__aline_rc_release:
    moveq.l #0, d0
    DISABLE_INTERRUPTS_SP
    subq.l  #1, (a0)
    seq     d0
    RESTORE_INTERRUPTS_SP
    and.b   #1, d0      ; make sure we return proper false and true values
    rts

__aline_ops_end:


;-------------------------------------------------------------------------------
; Invoked by the bus error handler if a bus error was triggered in supervisor
; mode by an instruction in [__aline_ops_start, __aline_ops_end). This means that
; user space passed a bad pointer to a Line A operation. We unwind the Line A
; handler and we turn its format $0 frame into a format $2 frame that looks like
; it was raised by excpt_raise(EXCPT_PAGE_ERROR) at the $Axxx instruction with
; the fault address of the bus error. The user process then receives the
; exception exactly as if it had made the bad memory access itself.
; Bus errors that we can not unwind safely go to the regular exception handler
; which halts the machine (68060 push/store buffer errors are imprecise and
; branch prediction errors aren't caused by the operation).
;
; Stack at this point:
; bus error frame (format $A, $B, $7 or $4)   <--- sp
; SR saved by DISABLE_INTERRUPTS_SP
; return address into __line_a_exception
; saved d2/a2
; Line A exception frame (format $0)
;
; d0, d2 and a2 are free here: d0 is the result register of the operation and
; d2/a2 are restored from the Line A handler save area.
__aline_fault:
    cmp.w   #$a008, 6(sp)           ; 68020/68030 short bus cycle fault
    beq.s   .fmt_a
    cmp.w   #$b008, 6(sp)           ; 68020/68030 long bus cycle fault
    beq.s   .fmt_b
    cmp.w   #$7008, 6(sp)           ; 68040 access error
    beq.s   .fmt_7
    cmp.w   #$4008, 6(sp)           ; 68060 access error
    beq.s   .fmt_4
    bra     __cpu_exception

.fmt_a:
    move.l  16(sp), d0              ; data cycle fault address
    lea     32(sp), a2
    bra.s   .unwind

.fmt_b:
    move.l  16(sp), d0              ; data cycle fault address
    lea     92(sp), a2
    bra.s   .unwind

.fmt_7:
    move.l  20(sp), d0              ; fault address
    lea     60(sp), a2
    bra.s   .unwind

.fmt_4:
    move.l  12(sp), d0              ; FSLW
    and.l   #FSLW_UNRECOV_MASK, d0
    bne     __cpu_exception
    move.l  8(sp), d0               ; fault address
    lea     16(sp), a2
    ; fall through

.unwind:
    move.w  (a2)+, sr               ; restore the interrupt mask the Line A handler ran with
    addq.l  #4, a2                  ; skip the return address into __line_a_exception
    move.l  a2, sp                  ; drop the bus error frame
    movem.l (sp)+, d2/a2            ; restore the user's d2/a2

    ; Convert the Line A format $0 frame into a format $2 frame
    subq.l  #4, sp
    move.l  4(sp), 0(sp)            ; SR, PC high word
    move.l  8(sp), 4(sp)            ; PC low word, format/vector word
    move.w  #ALINE_FAULT_FV, 6(sp)  ; format $2, vector CPU_VEC_SOFT_EXCPT + CPU_VEC_BUS_ERR
    move.l  d0, 8(sp)               ; fault address
    bra     __cpu_exception

