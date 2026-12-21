; SPDX-License-Identifier: MIT
;
; Copyright (c) 2025 Dietmar Planitzer
;

    xdef _abs
    xdef _labs



;-------------------------------------------------------------------------------
; int abs(int n)
; long labs(long n)
_abs:
_labs:
    cargs abs_n.l
    move.l  abs_n(sp), d0   ; d0 := n
    bpl.s   .1
    neg.l   d0
.1:
    rts
