; SPDX-License-Identifier: MIT
;
; Copyright (c) 2023 Dietmar Planitzer
;

    xdef ___syscall1
    xdef ___syscall2
    xdef ___syscall3
    xdef __syscall
    xdef __syscall_raw
    xdef __excpt_raise


; Offset of the errno field in the user space 'struct vcpu'. Checked in __vcpu_init.c
VCPU_UERRNO     equ 8


; System calls.
;
; NOTE: you are expected to use the _syscall() functions to invoke a system call.
; You should not use a trap instruction.
;
; Arguments are pushed from right to left on the stack. The left-most argument
; is the system call number. The system call result is returned in d0. This is -1
; if the system call has failed and errno is set in this case.
;
;
; INTERNAL
;
; Registers when using trap #0:
;
; d0:       system call number
; d1 - d7:  up to 7 argument words. A 64bit argument takes two registers. The high
;           word comes first
;
; The kernel returns the result in d0. A value >= 0 means success. A value < 0 is a
; negated error code and d1 is the user space data pointer of the vcpu in this case.
; This is a pointer to our 'struct vcpu' or NULL if it hasn't been set up yet. The
; kernel preserves all other registers. The stubs for 2 and 3 arguments rely on this:
; they keep d2 and d3 in a0 and a1 because this is faster than saving them on the
; stack.
;


;-------------------------------------------------------------------------------
; intptr_t __syscall1(int scno, ...)
; System call with at most one argument word
___syscall1:
    move.l  4(sp), d0
    move.l  8(sp), d1
    trap    #0
    tst.l   d0
    bmi.s   __syscall_error
    rts


;-------------------------------------------------------------------------------
; intptr_t __syscall2(int scno, ...)
; System call with two argument words
___syscall2:
    move.l  d2, a1
    movem.l 4(sp), d0 - d2
    trap    #0
    move.l  a1, d2
    tst.l   d0
    bmi.s   __syscall_error
    rts


;-------------------------------------------------------------------------------
; intptr_t __syscall3(int scno, ...)
; System call with three argument words
___syscall3:
    move.l  d2, a0
    move.l  d3, a1
    movem.l 4(sp), d0 - d3
    trap    #0
    move.l  a0, d2
    move.l  a1, d3
    tst.l   d0
    bmi.s   __syscall_error
    rts


;-------------------------------------------------------------------------------
; intptr_t _syscall(int scno, ...)
; System call with up to 7 argument words. Always reads 7 words from the stack. The
; kernel leaves some space at the top of the user stack so that this is safe even if
; the caller has passed fewer.
__syscall:
    movem.l d2 - d7, -(sp)
    movem.l (24 + 4)(sp), d0 - d7
    trap    #0
    movem.l (sp)+, d2 - d7
    tst.l   d0
    bmi.s   __syscall_error
    rts


;-------------------------------------------------------------------------------
; Common error path. Expects the negated error code in d0 and the pointer to the
; 'struct vcpu' or NULL in d1. Sets errno and returns -1 to the caller of the stub.
__syscall_error:
    neg.l   d0
    tst.l   d1
    beq.s   .1
    move.l  d1, a0
    move.l  d0, VCPU_UERRNO(a0)
.1:
    moveq.l #-1, d0
    rts


;-------------------------------------------------------------------------------
; intptr_t _syscall_raw(int scno)
__syscall_raw:
    move.l  4(sp), d0
    trap    #0
    rts


;-------------------------------------------------------------------------------
; int _excpt_raise(int cpu_code, void* _Nullable fault_addr)
__excpt_raise:
    move.l  4(sp), d0
    move.l  8(sp), d1
    trap    #2
    tst.l   d0
    bmi.s   __syscall_error
    rts
