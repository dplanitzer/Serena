;
;  __flt64touint64.s
;  libsc
;
;  Created by Dietmar Planitzer on 5/29/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;


    xdef __flt64touint64


;-------------------------------------------------------------------------------
; unsigned long long _flt64touint64(double v)
; Converts a double to an unsigned long long by truncating toward zero. Works
; directly on the IEEE 754 bit pattern with integer instructions only. Values in
; (-1, 0) and all other negative values return 0. Values >= 2^64, infinity and
; NaN return 2^64 - 1 (undefined behavior in C).
; d2 and d3 are preserved in the scratch registers a0 and a1.
__flt64touint64:
    inline
    cargs v64_h.l, v64_l.l
        movem.l v64_h(sp), d0-d1        ; d0 = sign, exponent, mantissa high; d1 = mantissa low
        move.l  d2, a0
        tst.l   d0
        bmi.s   .zero

        move.l  d0, d2
        swap    d2
        lsr.w   #4, d2
        and.w   #$7ff, d2               ; d2 = biased exponent
        sub.w   #1023, d2               ; d2 = e
        bmi.s   .zero                   ; |v| < 1
        cmp.w   #64, d2
        bhs.s   .overflow               ; v >= 2^64, infinity, NaN

        and.l   #$000fffff, d0
        or.l    #$00100000, d0          ; d0:d1 = m (53 bits with the hidden bit)

        sub.w   #52, d2                 ; v = m * 2^(e - 52)
        bmi.s   .shift_right
        beq.s   .done

        ; 0 < e - 52 < 12: shift m left
        move.l  d3, a1
        move.l  d1, d3
        lsl.l   d2, d0
        lsl.l   d2, d1
        eor.w   #31, d2                 ; 31 - s
        lsr.l   #1, d3
        lsr.l   d2, d3                  ; low >> (32 - s)
        or.l    d3, d0
        move.l  a1, d3
        bra.s   .done

.shift_right:
        ; 0 < 52 - e <= 52: shift m right. This drops the fraction bits
        neg.w   d2                      ; d2 = s
        cmp.w   #32, d2
        bhs.s   .shift_right_by_32_or_more
        move.l  d3, a1
        move.l  d0, d3
        lsr.l   d2, d1
        lsr.l   d2, d0
        eor.w   #31, d2                 ; 31 - s
        add.l   d3, d3
        lsl.l   d2, d3                  ; high << (32 - s)
        or.l    d3, d1
        move.l  a1, d3
        bra.s   .done

.shift_right_by_32_or_more:
        and.w   #31, d2                 ; s - 32
        move.l  d0, d1
        lsr.l   d2, d1
        moveq.l #0, d0
        bra.s   .done

.overflow:
        moveq.l #-1, d0
        moveq.l #-1, d1
        bra.s   .done

.zero:
        moveq.l #0, d0
        moveq.l #0, d1

.done:
        move.l  a0, d2
        rts
    einline
