;
;  fenv.s
;  libm
;
;  Created by Dietmar Planitzer on 2/18/24.
;  Copyright © 2024 Dietmar Planitzer. All rights reserved.
;

    xdef _feclearexcept
    xdef _feraiseexcept
    xdef _fegetexceptflag
    xdef _fesetexceptflag
    xdef _fetestexcept

    xdef _fegetround
    xdef _fesetround

    xdef _fegetenv
    xdef _feholdexcept
    xdef _fesetenv
    xdef _feupdateenv

    xdef _fesetexcept
    xdef _fetestexceptflag

    xdef _fegetmode
    xdef _fesetmode

    xdef _feenableexcept
    xdef _fedisableexcept

    xdef __FeDflMode
    xdef __FeDflEnv


FE_DIVBYZERO    equ     $4
FE_INEXACT      equ     $2
FE_INVALID      equ     $20
FE_OVERFLOW     equ     $10
FE_UNDERFLOW    equ     $8
_FE_INEX1       equ     $1
_FE_SNAN        equ     $40
_FE_BSUN        equ     $80

FE_ALL_EXCEPT   equ     (FE_DIVBYZERO | FE_INEXACT | FE_INVALID | FE_OVERFLOW | FE_UNDERFLOW)
_FE_ALL_EXCEPT  equ     (FE_ALL_EXCEPT | _FE_INEX1 | _FE_SNAN | _FE_BSUN)

; The FE_XXX values use the bit layout of the FPSR exception status byte and
; the FPCR exception enable byte (shifted down by 8 bits). The C exception
; flags correspond to the FPSR accrued exception byte (bits 7 - 0) which uses
; a different layout:
;   FE_XXX:  OPERR $20, OVFL $10, UNFL $08, DZ $04, INEX2 $02
;   accrued: IOP   $80, OVFL $40, UNFL $20, DZ $10, INEX  $08
; Thus 'accrued bits = FE_XXX << _FE_ACCRUED_SHIFT'.
_FE_ACCRUED_SHIFT   equ 2

FE_DOWNWARD         equ 2
FE_TONEAREST        equ 0
FE_TOWARDZERO       equ 1
FE_UPWARD           equ 3
FE_NUMROUNDINGMODES equ 4
FE_ALL_ROUND    equ     (FE_DOWNWARD | FE_TONEAREST | FE_TOWARDZERO | FE_UPWARD)


;-------------------------------------------------------------------------------
; int feclearexcept(int excepts)
_feclearexcept:
    cargs fece_excepts.l

    move.l  fece_excepts(sp), d0
    and.l   #FE_ALL_EXCEPT, d0
    cmp.l   #FE_ALL_EXCEPT, d0
    bne.s   .1

    ; clear all exceptions including the exception status byte
    fmove.l fpsr, d0
    clr.w   d0
    fmove.l d0, fpsr
    moveq.l #0, d0
    rts

.1:
    ; clear specific accrued exceptions
    lsl.l   #_FE_ACCRUED_SHIFT, d0
    not.l   d0
    fmove.l fpsr, d1
    and.l   d0, d1
    fmove.l d1, fpsr
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int feraiseexcept(int excepts)
; Raises the exceptions by executing FPU operations that trigger them. Thus an
; exception whose trap is enabled (feenableexcept()) traps. The exceptions are
; raised in the order invalid, divide-by-zero, overflow, underflow, inexact.
; Raising overflow or underflow also raises inexact. Operands are loaded from
; memory because FPU immediate operands are not supported by the 68060. Every
; operation is followed by a FNOP to force the FPU to report a pending trap
; right here rather than at some later FPU instruction in the caller.
; Uses only the scratch registers d0 and fp0.
_feraiseexcept:
    cargs fere_excepts.l

    move.l  fere_excepts(sp), d0

    btst    #5, d0                  ; FE_INVALID: 0 / 0
    beq.s   .1
    fmove.x __FeXZero, fp0
    fdiv.x  fp0, fp0
    fnop

.1:
    btst    #2, d0                  ; FE_DIVBYZERO: 1 / 0
    beq.s   .2
    fmove.x __FeXOne, fp0
    fdiv.x  __FeXZero, fp0
    fnop

.2:
    btst    #4, d0                  ; FE_OVERFLOW: max * max
    beq.s   .3
    fmove.x __FeXMax, fp0
    fmul.x  fp0, fp0
    fnop

.3:
    btst    #3, d0                  ; FE_UNDERFLOW: min * min
    beq.s   .4
    fmove.x __FeXMin, fp0
    fmul.x  fp0, fp0
    fnop

.4:
    btst    #1, d0                  ; FE_INEXACT: 1 / 3
    beq.s   .5
    fmove.x __FeXOne, fp0
    fdiv.x  __FeXThree, fp0
    fnop

.5:
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int fesetexcept(int excepts)
; Sets the accrued exception flags without triggering a trap.
_fesetexcept:
    cargs fese_excepts.l

    move.l  fese_excepts(sp), d0
    and.l   #FE_ALL_EXCEPT, d0
    lsl.l   #_FE_ACCRUED_SHIFT, d0
    fmove.l fpsr, d1
    or.l    d0, d1
    fmove.l d1, fpsr
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int fegetexceptflag(fexcept_t* _Nonnull flagp, int excepts)
_fegetexceptflag:
    cargs fegef_flagp.l, fegef_excepts.l

    move.l  fegef_excepts(sp), d0
    and.l   #FE_ALL_EXCEPT, d0
    move.l  fegef_flagp(sp), a0

    fmove.l fpsr, d1
    lsr.l   #_FE_ACCRUED_SHIFT, d1  ; accrued exceptions -> FE_XXX
    and.l   d0, d1
    move.w  d1, (a0)

    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int fesetexceptflag(const fexcept_t* _Nonnull flagp, int excepts)
_fesetexceptflag:
    cargs fesef_flagp.l, fesef_excepts.l

    move.l  fesef_excepts(sp), d0
    and.l   #FE_ALL_EXCEPT, d0
    move.l  fesef_flagp(sp), a0
    moveq.l #0, d1
    move.w  (a0), d1
    and.l   d0, d1                  ; d1 = *flagp & excepts
    lsl.l   #_FE_ACCRUED_SHIFT, d0
    lsl.l   #_FE_ACCRUED_SHIFT, d1
    not.l   d0

    move.l  d2, -(sp)
    fmove.l fpsr, d2
    and.l   d0, d2                  ; fpsr.accrued &= ~excepts
    or.l    d1, d2                  ; fpsr.accrued |= *flagp & excepts
    fmove.l d2, fpsr
    move.l  (sp)+, d2

    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int fetestexcept(int excepts)
_fetestexcept:
    cargs fete_excepts.l

    move.l  fete_excepts(sp), d0
    and.l   #FE_ALL_EXCEPT, d0
    fmove.l fpsr, d1
    lsr.l   #_FE_ACCRUED_SHIFT, d1  ; accrued exceptions -> FE_XXX
    and.l   d1, d0
    rts


;-------------------------------------------------------------------------------
; int fegetround(void)
_fegetround:
    fmove.l fpcr, d0
    lsr.b   #4, d0
    and.l   #FE_ALL_ROUND, d0
    rts


;-------------------------------------------------------------------------------
; int fesetround(int round)
_fesetround:
    cargs fesr_round.l

    move.l  fesr_round(sp), d0
    cmp.l   #FE_NUMROUNDINGMODES, d0
    bhs.s   .1

    fmove.l fpcr, d1
    bfins   d0, d1{26:2}
    fmove.l d1, fpcr
    moveq.l #0, d0
    rts

.1:
    moveq.l #-1, d0
    rts


;-------------------------------------------------------------------------------
; int fegetenv(fenv_t* _Nonnull envp)
_fegetenv:
    cargs fege_envp.l

    move.l  fege_envp(sp), a0
    fmove.l fpcr, 0(a0)
    fmove.l fpsr, 4(a0)
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int feholdexcept(fenv_t* _Nonnull envp)
_feholdexcept:
    cargs fehe_envp.l

    move.l  fehe_envp(sp), a0
    fmove.l fpcr, d0
    move.l  d0, 0(a0)
    fmove.l fpsr, d1
    move.l  d1, 4(a0)
    and.w   #$00ff, d0      ; disable all exception traps
    clr.w   d1              ; clear exception status and accrued exceptions
    fmove.l d0, fpcr
    fmove.l d1, fpsr
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int fesetenv(const fenv_t* _Nonnull envp)
_fesetenv:
    cargs fese_envp.l

    move.l  fese_envp(sp), a0
    fmove.l 0(a0), fpcr
    fmove.l 4(a0), fpsr
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int feupdateenv(const fenv_t* _Nonnull envp)
_feupdateenv:
    cargs feue_envp.l

    move.l  feue_envp(sp), a0

    ; remember the currently raised exceptions in FE_XXX format
    fmove.l fpsr, d1
    lsr.l   #_FE_ACCRUED_SHIFT, d1
    and.l   #FE_ALL_EXCEPT, d1

    ; install the new environment
    fmove.l 0(a0), fpcr
    fmove.l 4(a0), fpsr

    ; feraiseexcept(saved exceptions)
    move.l  d1, -(sp)
    bsr     _feraiseexcept
    addq.l  #4, sp

    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int fetestexceptflag(const fexcept_t* _Nonnull flagp, int excepts)
_fetestexceptflag:
    cargs fetef_flagp.l, fetef_excepts.l

    move.l  fetef_excepts(sp), d0
    move.l  fetef_flagp(sp), a0
    moveq.l #0, d1
    move.w  (a0), d1        ; fexcept_t is 16 bits wide
    and.l   d1, d0
    and.l   #FE_ALL_EXCEPT, d0
    rts


;-------------------------------------------------------------------------------
; int fegetmode(femode_t* _Nonnull modep)
_fegetmode:
    cargs fegm_modep.l

    move.l  fegm_modep(sp), a0
    fmove.l fpcr, d0
    and.l   #$00ff, d0
    move.l  d0, (a0)
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int fesetmode(const femode_t* _Nonnull modep)
_fesetmode:
    cargs fesm_modep.l

    move.l  fesm_modep(sp), a0
    move.l  (a0), d0
    and.l   #$00ff, d0
    fmove.l fpcr, d1
    bfins   d0, d1{24:8}
    fmove.l d1, fpcr
    moveq.l #0, d0
    rts


;-------------------------------------------------------------------------------
; int feenableexcept(int excepts)
; Returns the previously enabled exceptions.
_feenableexcept:
    cargs feee_excepts.l

    move.l  feee_excepts(sp), d0
    and.l   #FE_ALL_EXCEPT, d0
    
    move.l  d2, -(sp)
    fmove.l fpcr, d1
    move.l  d1, d2
    lsl.l   #8, d0
    or.l    d0, d1
    fmove.l d1, fpcr

    lsr.l   #8, d2
    and.l   #FE_ALL_EXCEPT, d2
    move.l  d2, d0

    move.l  (sp)+, d2
    rts


;-------------------------------------------------------------------------------
; int fedisableexcept(int excepts)
; Returns the previously enabled exceptions.
_fedisableexcept:
    cargs fede_excepts.l

    move.l  fede_excepts(sp), d0
    and.l   #FE_ALL_EXCEPT, d0
    lsl.l   #8, d0
    not.l   d0              ; ~(excepts << 8): keeps the rounding and precision mode
    
    move.l  d2, -(sp)
    fmove.l fpcr, d1
    move.l  d1, d2
    and.l   d0, d1
    fmove.l d1, fpcr

    lsr.l   #8, d2
    and.l   #FE_ALL_EXCEPT, d2
    move.l  d2, d0

    move.l  (sp)+, d2
    rts


    data

__FeDflMode:
    dc.l 0

__FeDflEnv:
    dc.l    0, 0

; Extended precision operands for feraiseexcept()
    cnop    0, 4
__FeXZero:
    dc.l    $00000000, $00000000, $00000000
__FeXOne:
    dc.l    $3fff0000, $80000000, $00000000
__FeXThree:
    dc.l    $40000000, $c0000000, $00000000
__FeXMax:                           ; largest finite extended value
    dc.l    $7ffe0000, $ffffffff, $ffffffff
__FeXMin:                           ; smallest normalized extended value
    dc.l    $00010000, $80000000, $00000000
