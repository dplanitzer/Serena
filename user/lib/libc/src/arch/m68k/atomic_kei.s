; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    include "../m68k-vbcc/__kei.i"


    xdef _atomic_int_exchange
    xdef _atomic_int_compare_exchange_strong
    xdef _atomic_int_fetch_add
    xdef _atomic_int_fetch_sub
    xdef _atomic_int_fetch_or
    xdef _atomic_int_fetch_xor
    xdef _atomic_int_fetch_and


;-------------------------------------------------------------------------------
; int atomic_int_exchange(volatile atomic_int* _Nonnull p, int val)
; IRQ safe
_atomic_int_exchange:
    KEI_JMP KEI_atomic_int_exchange


;-------------------------------------------------------------------------------
; bool atomic_int_compare_exchange_strong(volatile atomic_int* _Nonnull p, int* _Nonnull expected, int desired)
; IRQ safe
_atomic_int_compare_exchange_strong:
    KEI_JMP KEI_atomic_int_compare_exchange_strong


;-------------------------------------------------------------------------------
; int atomic_int_fetch_add(volatile atomic_int* _Nonnull p, int op)
; IRQ safe
_atomic_int_fetch_add:
    KEI_JMP KEI_atomic_int_fetch_add


;-------------------------------------------------------------------------------
; int atomic_int_fetch_sub(volatile atomic_int* _Nonnull p, int op)
; IRQ safe
_atomic_int_fetch_sub:
    KEI_JMP KEI_atomic_int_fetch_sub


;-------------------------------------------------------------------------------
; int atomic_int_fetch_or(volatile atomic_int* _Nonnull p, int op)
; IRQ safe
_atomic_int_fetch_or:
    KEI_JMP KEI_atomic_int_fetch_or


;-------------------------------------------------------------------------------
; int atomic_int_fetch_xor(volatile atomic_int* _Nonnull p, int op)
; IRQ safe
_atomic_int_fetch_xor:
    KEI_JMP KEI_atomic_int_fetch_xor


;-------------------------------------------------------------------------------
; int atomic_int_fetch_and(volatile atomic_int* _Nonnull p, int op)
; IRQ safe
_atomic_int_fetch_and:
    KEI_JMP KEI_atomic_int_fetch_and
