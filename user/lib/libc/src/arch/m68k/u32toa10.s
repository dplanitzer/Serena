; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xdef ___u32toa10


;-------------------------------------------------------------------------------
; char* _Nonnull __u32toa10(uint32_t val, char* _Nonnull ep)
; Writes the decimal digits of 'val' right aligned such that the last digit is stored
; right before 'ep'. Returns a pointer to the first digit.
___u32toa10:
    cargs   val.l, ep.l

    move.l  val(sp), d0
    move.l  ep(sp), a0

    ; The fast 16 bit division below only works if the quotient fits in 16 bits
.1:
    cmp.l   #10 * 65536, d0
    blo.s   .2
    divul.l #10, d1:d0          ; d1/d0 = remainder:quotient
    add.b   #'0', d1
    move.b  d1, -(a0)
    bra.s   .1

.2:
    divu.w  #10, d0             ; d0 = remainder:quotient (16 bit each)
    swap    d0
    add.b   #'0', d0
    move.b  d0, -(a0)
    clr.w   d0
    swap    d0                  ; d0 = quotient
    bne.s   .2

    move.l  a0, d0
    rts
