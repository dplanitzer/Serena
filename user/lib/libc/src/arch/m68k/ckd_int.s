;
;  ckd_int.s
;  libc, libsc
;
;  Created by Dietmar Planitzer on 12/14/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;


; Checked arithmetic for int and long. Both are 32 bits wide on the 68k and
; share the same code. The result is the wrapped 32 bit value. Signed overflow
; is reported by the V flag and unsigned overflow by the C flag. The 32 bit
; forms of MULS.L and MULU.L set V if the product doesn't fit into 32 bits. They
; are implemented by all CPUs from the 68020 to the 68060.

    xdef _ckd_int_add
    xdef _ckd_long_add
    xdef _ckd_uint_add
    xdef _ckd_ulong_add
    xdef _ckd_int_sub
    xdef _ckd_long_sub
    xdef _ckd_uint_sub
    xdef _ckd_ulong_sub
    xdef _ckd_int_mul
    xdef _ckd_long_mul
    xdef _ckd_uint_mul
    xdef _ckd_ulong_mul


;-------------------------------------------------------------------------------
; bool ckd_int_add(int* _Nonnull result, int a, int b)
; bool ckd_long_add(long* _Nonnull result, long a, long b)
; V is set on signed overflow
_ckd_int_add:
_ckd_long_add:
    inline
    cargs cia_result.l, cia_a.l, cia_b.l
        moveq.l #0, d0
        move.l  cia_a(sp), d1
        add.l   cia_b(sp), d1
        svs     d0
        move.l  cia_result(sp), a0
        move.l  d1, (a0)
        and.b   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_uint_add(unsigned int* _Nonnull result, unsigned int a, unsigned int b)
; bool ckd_ulong_add(unsigned long* _Nonnull result, unsigned long a, unsigned long b)
; C is set on unsigned overflow (carry)
_ckd_uint_add:
_ckd_ulong_add:
    inline
    cargs cua_result.l, cua_a.l, cua_b.l
        moveq.l #0, d0
        move.l  cua_a(sp), d1
        add.l   cua_b(sp), d1
        scs     d0
        move.l  cua_result(sp), a0
        move.l  d1, (a0)
        and.b   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_int_sub(int* _Nonnull result, int a, int b)
; bool ckd_long_sub(long* _Nonnull result, long a, long b)
; V is set on signed overflow
_ckd_int_sub:
_ckd_long_sub:
    inline
    cargs cis_result.l, cis_a.l, cis_b.l
        moveq.l #0, d0
        move.l  cis_a(sp), d1
        sub.l   cis_b(sp), d1
        svs     d0
        move.l  cis_result(sp), a0
        move.l  d1, (a0)
        and.b   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_uint_sub(unsigned int* _Nonnull result, unsigned int a, unsigned int b)
; bool ckd_ulong_sub(unsigned long* _Nonnull result, unsigned long a, unsigned long b)
; C is set on unsigned overflow (borrow, a < b)
_ckd_uint_sub:
_ckd_ulong_sub:
    inline
    cargs cus_result.l, cus_a.l, cus_b.l
        moveq.l #0, d0
        move.l  cus_a(sp), d1
        sub.l   cus_b(sp), d1
        scs     d0
        move.l  cus_result(sp), a0
        move.l  d1, (a0)
        and.b   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_int_mul(int* _Nonnull result, int a, int b)
; bool ckd_long_mul(long* _Nonnull result, long a, long b)
; V is set if the signed product doesn't fit into 32 bits
_ckd_int_mul:
_ckd_long_mul:
    inline
    cargs cim_result.l, cim_a.l, cim_b.l
        moveq.l #0, d0
        move.l  cim_a(sp), d1
        muls.l  cim_b(sp), d1
        svs     d0
        move.l  cim_result(sp), a0
        move.l  d1, (a0)
        and.b   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_uint_mul(unsigned int* _Nonnull result, unsigned int a, unsigned int b)
; bool ckd_ulong_mul(unsigned long* _Nonnull result, unsigned long a, unsigned long b)
; V is set if the unsigned product doesn't fit into 32 bits
_ckd_uint_mul:
_ckd_ulong_mul:
    inline
    cargs cum_result.l, cum_a.l, cum_b.l
        moveq.l #0, d0
        move.l  cum_a(sp), d1
        mulu.l  cum_b(sp), d1
        svs     d0
        move.l  cum_result(sp), a0
        move.l  d1, (a0)
        and.b   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline
