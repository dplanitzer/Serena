;
;  divmod64_kei.s
;  libc
;
;  Created by Dietmar Planitzer on 12/30/25.
;  Copyright © 2025 Dietmar Planitzer. All rights reserved.
;


    include "__kei.i"

    xdef __divsint64_020
    xdef __divsint64_060
    xdef __divuint64_020
    xdef __divuint64_060
    xdef __modsint64_020
    xdef __modsint64_060
    xdef __moduint64_020
    xdef __moduint64_060
    xdef __divmods64
    xdef __divmodu64


;-------------------------------------------------------------------------------
; long long _divsint64_020(long long dividend, long long divisor)
__divsint64_020:
    KEI_JMP KEI_divs64

;-------------------------------------------------------------------------------
; long long _divsint64_060(long long dividend, long long divisor)
__divsint64_060:
    KEI_JMP KEI_divs64

;-------------------------------------------------------------------------------
; unsigned long long _divuint64_020(unsigned long long dividend, unsigned long long divisor)
__divuint64_020:
    KEI_JMP KEI_divu64

;-------------------------------------------------------------------------------
; unsigned long long _divuint64_060(unsigned long long dividend, unsigned long long divisor)
__divuint64_060:
    KEI_JMP KEI_divu64

;-------------------------------------------------------------------------------
; long long _modsint64_020(long long dividend, long long divisor)
__modsint64_020:
    KEI_JMP KEI_mods64

;-------------------------------------------------------------------------------
; long long _modsint64_060(long long dividend, long long divisor)
__modsint64_060:
    KEI_JMP KEI_mods64

;-------------------------------------------------------------------------------
; unsigned long long _moduint64_020(unsigned long long dividend, unsigned long long divisor)
__moduint64_020:
    KEI_JMP KEI_modu64

;-------------------------------------------------------------------------------
; unsigned long long _moduint64_060(unsigned long long dividend, unsigned long long divisor)
__moduint64_060:
    KEI_JMP KEI_modu64

;-------------------------------------------------------------------------------
; void _divmods64(const iu64_t dividend_divisor[2], iu64_t* quotient, iu64_t* remainder)
__divmods64:
    KEI_JMP KEI_divmods64

;-------------------------------------------------------------------------------
; void _divmodu64(const iu64_t dividend_divisor[2], iu64_t* quotient, iu64_t* remainder)
__divmodu64:
    KEI_JMP KEI_divmodu64
