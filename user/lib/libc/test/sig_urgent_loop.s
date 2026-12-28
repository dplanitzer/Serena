; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xdef _sig_urgent_loop


;-------------------------------------------------------------------------------
; int sig_urgent_loop(volatile int* _Nonnull pStop)
; Runs until '*pStop' is not 0. Checks all the time that nobody changes the
; condition codes between a compare and the branches that follow it and that
; nobody changes the registers. Returns 0 if everything is fine; 1 if the condition
; codes have changed and 2 if a register has changed.
_sig_urgent_loop:
    cargs #48, sul_stop.l

    movem.l d2 - d7 / a2 - a6, -(sp)

    move.l  sul_stop(sp), a6

    move.l  #$5a5a5a5a, d0
    move.l  #$5a5a5a5a, d1
    move.l  #1, d2
    move.l  #2, d3
    move.l  #$d4d4d4d4, d4
    move.l  #$d5d5d5d5, d5
    move.l  #$d6d6d6d6, d6
    move.l  #$d7d7d7d7, d7
    move.l  #$a0a0a0a0, a0
    move.l  #$a1a1a1a1, a1
    move.l  #$a2a2a2a2, a2
    move.l  #$a3a3a3a3, a3
    move.l  #$a4a4a4a4, a4
    move.l  #$a5a5a5a5, a5

.loop:
    rept 16
    cmp.l   d1, d0              ; equal: Z = 1
    bne     .bad_ccr
    cmp.l   d3, d2              ; 1 - 2: N = 1, C = 1
    bpl     .bad_ccr
    bcc     .bad_ccr
    endr

    cmp.l   #$5a5a5a5a, d0
    bne     .bad_reg
    cmp.l   #$5a5a5a5a, d1
    bne     .bad_reg
    cmp.l   #1, d2
    bne     .bad_reg
    cmp.l   #2, d3
    bne     .bad_reg
    cmp.l   #$d4d4d4d4, d4
    bne     .bad_reg
    cmp.l   #$d5d5d5d5, d5
    bne     .bad_reg
    cmp.l   #$d6d6d6d6, d6
    bne     .bad_reg
    cmp.l   #$d7d7d7d7, d7
    bne     .bad_reg
    cmp.l   #$a0a0a0a0, a0
    bne     .bad_reg
    cmp.l   #$a1a1a1a1, a1
    bne     .bad_reg
    cmp.l   #$a2a2a2a2, a2
    bne     .bad_reg
    cmp.l   #$a3a3a3a3, a3
    bne     .bad_reg
    cmp.l   #$a4a4a4a4, a4
    bne     .bad_reg
    cmp.l   #$a5a5a5a5, a5
    bne     .bad_reg

    tst.l   (a6)
    beq     .loop

    moveq.l #0, d0
    bra.s   .done

.bad_ccr:
    moveq.l #1, d0
    bra.s   .done

.bad_reg:
    moveq.l #2, d0

.done:
    movem.l (sp)+, d2 - d7 / a2 - a6
    rts
