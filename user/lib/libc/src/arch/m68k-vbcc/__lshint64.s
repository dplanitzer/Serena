;
;  __lshint64.s
;  libsc
;
;  Created by Dietmar Planitzer on 2/2/21.
;  Copyright © 2021 Dietmar Planitzer. All rights reserved.
;


    xdef __lshint64
    xdef __lshuint64


;-------------------------------------------------------------------------------
; long long _lshint64(long long x, int s)
; unsigned long long _lshuint64(unsigned long long x, int s)
; 64bit logical shift left. Returns the result in d0 (high) / d1 (low).
; d2 and d3 are preserved in the scratch registers a0 and a1.
__lshint64:
__lshuint64:
    inline
    cargs lsi64_xh.l, lsi64_xl.l, lsi64_s.l
        movem.l lsi64_xh(sp), d0-d1     ; d0 = high long, d1 = low long
        move.l  d2, a0
        move.l  lsi64_s(sp), d2
        and.w   #63, d2                 ; d2 = s
        beq.s   .done
        cmp.w   #32, d2
        bhs.s   .shift_by_32_or_more

        ; 0 < s < 32: high = (high << s) | (low >> (32 - s)); low <<= s
        move.l  d3, a1
        move.l  d1, d3
        lsl.l   d2, d0
        lsl.l   d2, d1
        eor.w   #31, d2                 ; 31 - s
        lsr.l   #1, d3
        lsr.l   d2, d3                  ; low >> (32 - s)
        or.l    d3, d0
        move.l  a1, d3
        move.l  a0, d2
        rts

.shift_by_32_or_more:
        ; 32 <= s < 64: high = low << (s - 32); low = 0
        and.w   #31, d2                 ; s - 32
        move.l  d1, d0
        lsl.l   d2, d0
        moveq.l #0, d1

.done:
        move.l  a0, d2
        rts
    einline
