;
;  __rshuint64.s
;  libsc
;
;  Created by Dietmar Planitzer on 2/2/21.
;  Copyright © 2021 Dietmar Planitzer. All rights reserved.
;


    xdef __rshuint64


;-------------------------------------------------------------------------------
; unsigned long long _rshuint64(unsigned long long x, int s)
; 64bit logical shift right. Returns the result in d0 (high) / d1 (low).
; d2 and d3 are preserved in the scratch registers a0 and a1.
__rshuint64:
    inline
    cargs rui64_xh.l, rui64_xl.l, rui64_s.l
        movem.l rui64_xh(sp), d0-d1     ; d0 = high long, d1 = low long
        move.l  d2, a0
        move.l  rui64_s(sp), d2
        and.w   #63, d2                 ; d2 = s
        beq.s   .done
        cmp.w   #32, d2
        bhs.s   .shift_by_32_or_more

        ; 0 < s < 32: low = (low >> s) | (high << (32 - s)); high >>= s
        move.l  d3, a1
        move.l  d0, d3
        lsr.l   d2, d1
        lsr.l   d2, d0
        eor.w   #31, d2                 ; 31 - s
        add.l   d3, d3
        lsl.l   d2, d3                  ; high << (32 - s)
        or.l    d3, d1
        move.l  a1, d3
        move.l  a0, d2
        rts

.shift_by_32_or_more:
        ; 32 <= s < 64: low = high >> (s - 32); high = 0
        and.w   #31, d2                 ; s - 32
        move.l  d0, d1
        lsr.l   d2, d1
        moveq.l #0, d0

.done:
        move.l  a0, d2
        rts
    einline
