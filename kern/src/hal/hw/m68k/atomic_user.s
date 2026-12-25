; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

;
; Atomic operations for user space. User space calls these functions directly in
; user mode through the KEI table (see kei.c). There are two implementations:
; - _uras_xxx: restartable sequences. Used by default
; - _ualn_xxx: Line A instructions (see aline.s). Slower because every operation is a
;              trip through an exception handler. They don't need any support from the
;              interrupt handlers though and this makes them useful for bringing up the
;              kernel on a new platform. See CONFIG_ALINE_ATOMICS in kei.c
;

    include "cpu.i"
    include <machine/m68k/kei.i>

    xdef __uras_start

    xdef __uras_atomic_int_exchange
    xdef __uras_atomic_int_compare_exchange_strong
    xdef __uras_atomic_int_fetch_add
    xdef __uras_atomic_int_fetch_sub
    xdef __uras_atomic_int_fetch_or
    xdef __uras_atomic_int_fetch_xor
    xdef __uras_atomic_int_fetch_and
    xdef __uras_rc_release

    xdef __ualn_atomic_int_exchange
    xdef __ualn_atomic_int_compare_exchange_strong
    xdef __ualn_atomic_int_fetch_add
    xdef __ualn_atomic_int_fetch_sub
    xdef __ualn_atomic_int_fetch_or
    xdef __ualn_atomic_int_fetch_xor
    xdef __ualn_atomic_int_fetch_and
    xdef __ualn_rc_release


;-------------------------------------------------------------------------------
; Restartable sequences
;
; These functions are atomic with respect to all other virtual processors on a
; machine with a single CPU. They read the old value and then write the new value
; with a separate instruction. The interrupt handlers move the PC back to the start
; of the function if they have interrupted it before the write was executed (see
; RESTART_USER_ATOMIC in cpu.i). So the function never continues with an old value
; that another virtual processor may have changed in the meantime.
;
; Every function occupies a slot of URAS_SLOT_SIZE bytes. The last word of the slot
; is the offset of the write instruction. Rules for the instructions up to and
; including the write:
; - they must not write to memory, except for the final write
; - they must not change the stack pointer
; - they may only change d0/d1/a0/a1
; - the write must be a single instruction that is atomic with respect to interrupts
; This way it is always safe to execute them again from the start.

; URAS_END <function>, <label of the write instruction>
    macro URAS_END
        dcb.b   URAS_COMMIT_OFFSET - (* - \1), 0
        dc.w    \2 - \1
    endm


    cnop 0,4
__uras_start:

; int atomic_int_exchange(volatile atomic_int* _Nonnull p, int val)
__uras_atomic_int_exchange:
        move.l  4(sp), a0
        move.l  8(sp), d1
        move.l  (a0), d0
.write:
        move.l  d1, (a0)
        rts
    URAS_END __uras_atomic_int_exchange, .write

; bool atomic_int_compare_exchange_strong(volatile atomic_int* _Nonnull p, int* _Nonnull expected, int desired)
__uras_atomic_int_compare_exchange_strong:
        move.l  4(sp), a0
        move.l  8(sp), a1
        move.l  12(sp), d1
        move.l  (a0), d0
        cmp.l   (a1), d0
        bne.s   .not_same
.write:
        move.l  d1, (a0)
        moveq.l #1, d0
        rts
.not_same:
        move.l  d0, (a1)
        moveq.l #0, d0
        rts
    URAS_END __uras_atomic_int_compare_exchange_strong, .write

; int atomic_int_fetch_add(volatile atomic_int* _Nonnull p, int op)
__uras_atomic_int_fetch_add:
        move.l  4(sp), a0
        move.l  8(sp), d1
        move.l  (a0), d0
.write:
        add.l   d1, (a0)
        rts
    URAS_END __uras_atomic_int_fetch_add, .write

; int atomic_int_fetch_sub(volatile atomic_int* _Nonnull p, int op)
__uras_atomic_int_fetch_sub:
        move.l  4(sp), a0
        move.l  8(sp), d1
        move.l  (a0), d0
.write:
        sub.l   d1, (a0)
        rts
    URAS_END __uras_atomic_int_fetch_sub, .write

; int atomic_int_fetch_or(volatile atomic_int* _Nonnull p, int op)
__uras_atomic_int_fetch_or:
        move.l  4(sp), a0
        move.l  8(sp), d1
        move.l  (a0), d0
.write:
        or.l    d1, (a0)
        rts
    URAS_END __uras_atomic_int_fetch_or, .write

; int atomic_int_fetch_xor(volatile atomic_int* _Nonnull p, int op)
__uras_atomic_int_fetch_xor:
        move.l  4(sp), a0
        move.l  8(sp), d1
        move.l  (a0), d0
.write:
        eor.l   d1, (a0)
        rts
    URAS_END __uras_atomic_int_fetch_xor, .write

; int atomic_int_fetch_and(volatile atomic_int* _Nonnull p, int op)
__uras_atomic_int_fetch_and:
        move.l  4(sp), a0
        move.l  8(sp), d1
        move.l  (a0), d0
.write:
        and.l   d1, (a0)
        rts
    URAS_END __uras_atomic_int_fetch_and, .write

__uras_end:
    if (__uras_end - __uras_start) <> (URAS_SLOT_COUNT * URAS_SLOT_SIZE)
        fail "URAS_SLOT_COUNT is wrong"
    endif


; bool rc_release(volatile ref_count_t* _Nonnull rc)
; Doesn't have to be restartable: a single instruction updates the count and tells us
; whether it has reached zero.
__uras_rc_release:
        move.l  4(sp), a0
        moveq.l #0, d0
        subq.l  #1, (a0)
        seq     d0
        neg.b   d0          ; make sure we return proper false and true values
        rts


;-------------------------------------------------------------------------------
; Line A instructions

; int atomic_int_exchange(volatile atomic_int* _Nonnull p, int val)
__ualn_atomic_int_exchange:
        move.l  4(sp), a0
        move.l  8(sp), d1
        dc.w    ATOMIC_INT_EXCHANGE
        rts

; bool atomic_int_compare_exchange_strong(volatile atomic_int* _Nonnull p, int* _Nonnull expected, int desired)
__ualn_atomic_int_compare_exchange_strong:
        move.l  4(sp), a0
        move.l  8(sp), a1
        move.l  12(sp), d1
        dc.w    ATOMIC_INT_COMPARE_EXCHANGE_STRONG
        rts

; int atomic_int_fetch_add(volatile atomic_int* _Nonnull p, int op)
__ualn_atomic_int_fetch_add:
        move.l  4(sp), a0
        move.l  8(sp), d1
        dc.w    ATOMIC_INT_FETCH_ADD
        rts

; int atomic_int_fetch_sub(volatile atomic_int* _Nonnull p, int op)
__ualn_atomic_int_fetch_sub:
        move.l  4(sp), a0
        move.l  8(sp), d1
        dc.w    ATOMIC_INT_FETCH_SUB
        rts

; int atomic_int_fetch_or(volatile atomic_int* _Nonnull p, int op)
__ualn_atomic_int_fetch_or:
        move.l  4(sp), a0
        move.l  8(sp), d1
        dc.w    ATOMIC_INT_FETCH_OR
        rts

; int atomic_int_fetch_xor(volatile atomic_int* _Nonnull p, int op)
__ualn_atomic_int_fetch_xor:
        move.l  4(sp), a0
        move.l  8(sp), d1
        dc.w    ATOMIC_INT_FETCH_XOR
        rts

; int atomic_int_fetch_and(volatile atomic_int* _Nonnull p, int op)
__ualn_atomic_int_fetch_and:
        move.l  4(sp), a0
        move.l  8(sp), d1
        dc.w    ATOMIC_INT_FETCH_AND
        rts

; bool rc_release(volatile ref_count_t* _Nonnull rc)
__ualn_rc_release:
        move.l  4(sp), a0
        dc.w    RC_RELEASE
        rts
