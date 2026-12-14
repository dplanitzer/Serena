;
;  ckd_llong.s
;  libc, libsc
;
;  Created by Dietmar Planitzer on 12/14/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;


; Checked addition and subtraction for long long. The 64 bit operation is
; ADD.L/SUB.L on the low longs followed by ADDX.L/SUBX.L on the high longs.
; The V and C flags of the second instruction report signed and unsigned
; overflow of the whole 64 bit operation. The result is the wrapped 64 bit
; value. Multiplication is in ext/ckd_llong.c.
; d0 can't be cleared before the operation like in ckd_int.s because all data
; registers are needed. AND.L clears its upper bytes afterwards instead.

    xdef _ckd_llong_add
    xdef _ckd_ullong_add
    xdef _ckd_llong_sub
    xdef _ckd_ullong_sub


;-------------------------------------------------------------------------------
; bool ckd_llong_add(long long* _Nonnull result, long long a, long long b)
; V is set on signed overflow
; d2 and d3 are preserved in the scratch registers a0 and a1.
_ckd_llong_add:
    inline
    cargs cla_result.l, cla_ah.l, cla_al.l, cla_bh.l, cla_bl.l
        move.l  d2, a0
        move.l  d3, a1
        move.l  cla_al(sp), d1
        move.l  cla_ah(sp), d2
        move.l  cla_bh(sp), d3
        add.l   cla_bl(sp), d1      ; low long. X = carry / borrow
        addx.l  d3, d2              ; high long. V and C describe the 64 bit operation
        svs     d0
        move.l  a1, d3
        move.l  cla_result(sp), a1
        move.l  d2, (a1)+
        move.l  d1, (a1)
        move.l  a0, d2
        and.l   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_ullong_add(unsigned long long* _Nonnull result, unsigned long long a, unsigned long long b)
; C is set on unsigned overflow (carry)
; d2 and d3 are preserved in the scratch registers a0 and a1.
_ckd_ullong_add:
    inline
    cargs cula_result.l, cula_ah.l, cula_al.l, cula_bh.l, cula_bl.l
        move.l  d2, a0
        move.l  d3, a1
        move.l  cula_al(sp), d1
        move.l  cula_ah(sp), d2
        move.l  cula_bh(sp), d3
        add.l   cula_bl(sp), d1      ; low long. X = carry / borrow
        addx.l  d3, d2              ; high long. V and C describe the 64 bit operation
        scs     d0
        move.l  a1, d3
        move.l  cula_result(sp), a1
        move.l  d2, (a1)+
        move.l  d1, (a1)
        move.l  a0, d2
        and.l   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_llong_sub(long long* _Nonnull result, long long a, long long b)
; V is set on signed overflow
; d2 and d3 are preserved in the scratch registers a0 and a1.
_ckd_llong_sub:
    inline
    cargs cls_result.l, cls_ah.l, cls_al.l, cls_bh.l, cls_bl.l
        move.l  d2, a0
        move.l  d3, a1
        move.l  cls_al(sp), d1
        move.l  cls_ah(sp), d2
        move.l  cls_bh(sp), d3
        sub.l   cls_bl(sp), d1      ; low long. X = carry / borrow
        subx.l  d3, d2              ; high long. V and C describe the 64 bit operation
        svs     d0
        move.l  a1, d3
        move.l  cls_result(sp), a1
        move.l  d2, (a1)+
        move.l  d1, (a1)
        move.l  a0, d2
        and.l   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline

;-------------------------------------------------------------------------------
; bool ckd_ullong_sub(unsigned long long* _Nonnull result, unsigned long long a, unsigned long long b)
; C is set on unsigned overflow (borrow, a < b)
; d2 and d3 are preserved in the scratch registers a0 and a1.
_ckd_ullong_sub:
    inline
    cargs culs_result.l, culs_ah.l, culs_al.l, culs_bh.l, culs_bl.l
        move.l  d2, a0
        move.l  d3, a1
        move.l  culs_al(sp), d1
        move.l  culs_ah(sp), d2
        move.l  culs_bh(sp), d3
        sub.l   culs_bl(sp), d1      ; low long. X = carry / borrow
        subx.l  d3, d2              ; high long. V and C describe the 64 bit operation
        scs     d0
        move.l  a1, d3
        move.l  culs_result(sp), a1
        move.l  d2, (a1)+
        move.l  d1, (a1)
        move.l  a0, d2
        and.l   #1, d0      ; make sure we return 0 (false) or 1 (true)
        rts
    einline
