;
;  __rshsint64.s
;  libsc
;
;  Created by Dietmar Planitzer on 2/2/21.
;  Copyright © 2021 Dietmar Planitzer. All rights reserved.
;


    xdef __rshsint64


;-------------------------------------------------------------------------------
; long long _rshsint64(long long x, int s)
; 64bit arithmetic shift right. Returns the result in d0 (high) / d1 (low).
; d2 and d3 are preserved in the scratch registers a0 and a1.
__rshsint64:
    inline
    cargs rsi64_xh.l, rsi64_xl.l, rsi64_s.l
        movem.l rsi64_xh(sp), d0-d1     ; d0 = high long, d1 = low long
        move.l  d2, a0
        move.l  rsi64_s(sp), d2
        and.w   #63, d2                 ; d2 = s
        beq.s   .done
        cmp.w   #32, d2
        bhs.s   .shift_by_32_or_more

        ; 0 < s < 32: low = (low >> s) | (high << (32 - s)); high >>= s
        move.l  d3, a1
        move.l  d0, d3
        lsr.l   d2, d1
        asr.l   d2, d0
        eor.w   #31, d2                 ; 31 - s
        add.l   d3, d3
        lsl.l   d2, d3                  ; high << (32 - s)
        or.l    d3, d1
        move.l  a1, d3
        move.l  a0, d2
        rts

.shift_by_32_or_more:
        ; 32 <= s < 64: low = high >> (s - 32); high = sign of high
        and.w   #31, d2                 ; s - 32
        move.l  d0, d1
        asr.l   d2, d1
        add.l   d0, d0                  ; X = sign bit
        subx.l  d0, d0                  ; high = 0 or -1

.done:
        move.l  a0, d2
        rts
    einline
