;
;  mul64_kei.s
;  libc
;
;  Created by Dietmar Planitzer on 12/30/25.
;  Copyright © 2025 Dietmar Planitzer. All rights reserved.
;


    include "__kei.i"

    xdef __mulint64_020
    xdef __mulint64_060
    xdef __mulsint64_020
    xdef __mulsint64_060
    xdef __muluint64_020
    xdef __muluint64_060


;-------------------------------------------------------------------------------
; long long _mulint64_020(long long x, long long y)
__mulint64_020:
    KEI_JMP KEI_muls64_64

;-------------------------------------------------------------------------------
; long long _mulint64_060(long long x, long long y)
__mulint64_060:
    KEI_JMP KEI_muls64_64

;-------------------------------------------------------------------------------
; long long _mulsint64_020(long long x, long long y)
__mulsint64_020:
    KEI_JMP KEI_muls64_64

;-------------------------------------------------------------------------------
; long long _mulsint64_060(long long x, long long y)
__mulsint64_060:
    KEI_JMP KEI_muls64_64

;-------------------------------------------------------------------------------
; unsigned long long _muluint64_020(unsigned long long x, unsigned long long y)
__muluint64_020:
    KEI_JMP KEI_mulu64_64

;-------------------------------------------------------------------------------
; unsigned long long _muluint64_060(unsigned long long x, unsigned long long y)
__muluint64_060:
    KEI_JMP KEI_mulu64_64
