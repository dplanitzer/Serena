;
;  arch/m68k/fpcr.s
;  libc
;
;  Created by Dietmar Planitzer on 12/14/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;

; Serena runs the FPU with extended (64 bit mantissa) rounding precision. Code
; like dtoa.c (strtod(), dtoa()) requires that the FPU rounds to double (53 bit
; mantissa) precision. Otherwise results may be rounded twice and end up off by
; one bit. These functions switch the rounding precision temporarily.

    xdef ___fpcr_set_double_prec
    xdef ___fpcr_restore


; FPCR mode byte: bits 7-6 rounding precision (00 extended, 01 single, 10 double)
FPCR_PREC_MASK      equ $c0
FPCR_PREC_DOUBLE    equ $80


;-------------------------------------------------------------------------------
; unsigned long __fpcr_set_double_prec(void)
; Sets the rounding precision to double. Keeps the rounding mode and the
; exception enables. Returns the old FPCR value.
___fpcr_set_double_prec:
    fmove.l fpcr, d0
    move.l  d0, d1
    and.l   #~FPCR_PREC_MASK, d1
    or.l    #FPCR_PREC_DOUBLE, d1
    fmove.l d1, fpcr
    rts


;-------------------------------------------------------------------------------
; void __fpcr_restore(unsigned long fpcr)
; Restores the FPCR value that __fpcr_set_double_prec() returned.
___fpcr_restore:
    fmove.l 4(sp), fpcr
    rts
