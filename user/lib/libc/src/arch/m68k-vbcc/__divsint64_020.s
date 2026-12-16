;
;  arch/m68k-vbcc/__divsint64_020.s
;  libsc
;
;  Created by Dietmar Planitzer on 12/29/25.
;  Copyright © 2025 Dietmar Planitzer. All rights reserved.
;

    xdef __divsint64_020
    xdef __divsint64_060
    xref __divmods64


;-------------------------------------------------------------------------------
; long long _divsint64_020(long long dividend, long long divisor)
; long long _divsint64_060(long long dividend, long long divisor)
; The 32bit DIVSL.L/DIVUL.L instructions are implemented by the 68060, so the
; 68020 and 68060 versions are the same code.
__divsint64_020:
__divsint64_060:
            cargs   #(8 + 4), dividend_h.l, dividend_l.l, divisor_h.l, divisor_l.l
quotient_l  equ     4
quotient_h  equ     0

    move.l  -8 + dividend_h(sp), d0
    move.l  -8 + divisor_h(sp), d1
    bne.s   .do_full_div
    tst.l   d0
    bne.s   .do_full_div

    ; divsl.l is a signed 32 bit division. Both values must be in [0, 2^31)
    move.l  -8 + dividend_l(sp), d1
    bmi.s   .do_full_div
    move.l  -8 + divisor_l(sp), d0
    bmi.s   .do_full_div
    divsl.l d0, d0:d1       ; d0/d1 = remainder_l:quotient_l
    moveq.l #0, d0
    rts

.do_full_div:
    subq.l  #8, sp  ; quotient

    clr.l   -(sp)
    pea     4 + quotient_h(a7)
    pea     8 + dividend_h(a7)
    jsr     __divmods64

    move.l  12 + quotient_h(a7), d0
    move.l  12 + quotient_l(a7), d1
    
    add.l   #(12 + 8), sp
    rts
