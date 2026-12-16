;
;  arch/m68k-vbcc/__moduint64_020.s
;  libsc
;
;  Created by Dietmar Planitzer on 12/30/25.
;  Copyright © 2025 Dietmar Planitzer. All rights reserved.
;

    xdef __moduint64_020
    xdef __moduint64_060
    xref __divmodu64


;-------------------------------------------------------------------------------
; unsigned long long _moduint64_020(unsigned long long dividend, unsigned long long divisor)
; unsigned long long _moduint64_060(unsigned long long dividend, unsigned long long divisor)
; The 32bit DIVSL.L/DIVUL.L instructions are implemented by the 68060, so the
; 68020 and 68060 versions are the same code.
__moduint64_020:
__moduint64_060:
            cargs   #(16 + 4), dividend_h.l, dividend_l.l, divisor_h.l, divisor_l.l
quotient_l  equ     12
quotient_h  equ     8
remainder_l equ     4
remainder_h equ     0

    move.l  -16 + dividend_h(sp), d0
    move.l  -16 + divisor_h(sp), d1
    bne.s   .do_full_div
    tst.l   d0
    bne.s   .do_full_div

    move.l  -16 + dividend_l(sp), d0
    move.l  -16 + divisor_l(sp), d1
    divul.l d1, d1:d0       ; d1/d0 = remainder_l:quotient_l
    moveq.l #0, d0
    rts

.do_full_div:
    sub.l   #16, sp  ; remainder, quotient

    pea     0 + remainder_h(a7)
    pea     4 + quotient_h(a7)
    pea     8 + dividend_h(a7)
    jsr     __divmodu64

    move.l  12 + remainder_h(a7), d0
    move.l  12 + remainder_l(a7), d1
    
    add.l   #(12 + 16), sp
    rts
