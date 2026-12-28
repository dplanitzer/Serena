; SPDX-License-Identifier: MIT
;
; Copyright (c) 2023 Dietmar Planitzer
;

    xdef __syscall
    xdef __syscall_raw
    xdef __excpt_raise


; Offset of the errno field in the user space 'struct vcpu'. Checked in __vcpu_init.c
VCPU_UERRNO     equ 8


; System call.
;
; NOTE: you are expected to use the _syscall() function to invoke a system call.
; You should not use a trap instruction.
;
; Layout of the user stack when using _syscall():
;
; Arguments are pushed from right to left on the stack. The left-most argument
; is the system call number. The system call result is returned in d0. This is -1
; if the system call has failed and errno is set in this case.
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
; The kernel returns the result in d0. A value >= 0 means success. A value < 0 is a
; negated error code and d1 is the user space data pointer of the vcpu in this case.
; This is a pointer to our 'struct vcpu' or NULL if it hasn't been set up yet.
;


;-------------------------------------------------------------------------------
; intptr_t _syscall(int scno, ...)
__syscall:
    trap    #0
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
; intptr_t _syscall_raw(int scno, ...)
__syscall_raw:
    trap    #0
    rts


;-------------------------------------------------------------------------------
; int _excpt_raise(int cpu_code, void* _Nullable fault_addr)
__excpt_raise:
    trap    #2
    tst.l   d0
    bmi.s   __syscall_error
    rts
