; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xdef _strcmp


;-------------------------------------------------------------------------------
; int strcmp(const char * _Nonnull lhs, const char * _Nonnull rhs)
_strcmp:
    cargs lhs.l, rhs.l

    move.l  lhs(sp), a0
    move.l  rhs(sp), a1

.1:
    move.b  (a0)+, d0
    cmp.b   (a1)+, d0
    bne.s   .2
    tst.b   d0
    bne.s   .1

    moveq.l #0, d0
    rts

.2:
    blo.s   .3      ; (*((const unsigned char*)lhs) < *((const unsigned char*)rhs)) ? -1 : 1
    moveq.l #1, d0
    rts

.3:
    moveq.l #-1, d0
    rts
