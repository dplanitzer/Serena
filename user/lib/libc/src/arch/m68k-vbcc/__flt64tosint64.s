;
;  __flt64tosint64.s
;  libsc
;
;  Created by Dietmar Planitzer on 5/29/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;


    xdef __flt64tosint64

    xref __flt64touint64


;-------------------------------------------------------------------------------
; long long _flt64tosint64(double v)
; Converts a double to a long long by truncating toward zero. Converts |v| with
; the unsigned version and then applies the sign. -2^63 converts to LLONG_MIN.
; Values outside of the long long range, infinity and NaN return an undefined
; value (undefined behavior in C).
__flt64tosint64:
    inline
    cargs v64_h.l, v64_l.l
        move.l  v64_l(sp), -(sp)
        move.l  v64_h+4(sp), d0
        and.l   #$7fffffff, d0          ; |v|
        move.l  d0, -(sp)
        jsr     __flt64touint64(pc)
        addq.l  #8, sp

        tst.b   v64_h(sp)               ; sign of v
        bpl.s   .done
        neg.l   d1
        negx.l  d0

.done:
        rts
    einline
