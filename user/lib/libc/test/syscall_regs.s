; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xdef _syscall_regs


;-------------------------------------------------------------------------------
; int syscall_regs(intptr_t (*stub)(int scno, ...), int scno, intptr_t arg)
; Calls the system call stub 'stub' with the system call number 'scno', the argument
; 'arg' and 6 more arguments. Returns 0 if the stub has preserved all registers that
; a function has to preserve and 1 otherwise.
_syscall_regs:
    cargs #48, srg_stub.l, srg_scno.l, srg_arg.l

    movem.l d2 - d7 / a2 - a6, -(sp)

    move.l  srg_stub(sp), a0
    move.l  srg_scno(sp), d0
    move.l  srg_arg(sp), d1

    move.l  #$d2d2d2d2, d2
    move.l  #$d3d3d3d3, d3
    move.l  #$d4d4d4d4, d4
    move.l  #$d5d5d5d5, d5
    move.l  #$d6d6d6d6, d6
    move.l  #$d7d7d7d7, d7
    move.l  #$a2a2a2a2, a2
    move.l  #$a3a3a3a3, a3
    move.l  #$a4a4a4a4, a4
    move.l  #$a5a5a5a5, a5
    move.l  sp, a6

    move.l  #7, -(sp)
    move.l  #6, -(sp)
    move.l  #5, -(sp)
    move.l  #4, -(sp)
    move.l  #3, -(sp)
    move.l  #2, -(sp)
    move.l  d1, -(sp)
    move.l  d0, -(sp)
    jsr     (a0)
    lea     32(sp), sp

    cmp.l   sp, a6
    bne.s   .bad_sp
    cmp.l   #$d2d2d2d2, d2
    bne.s   .bad
    cmp.l   #$d3d3d3d3, d3
    bne.s   .bad
    cmp.l   #$d4d4d4d4, d4
    bne.s   .bad
    cmp.l   #$d5d5d5d5, d5
    bne.s   .bad
    cmp.l   #$d6d6d6d6, d6
    bne.s   .bad
    cmp.l   #$d7d7d7d7, d7
    bne.s   .bad
    cmp.l   #$a2a2a2a2, a2
    bne.s   .bad
    cmp.l   #$a3a3a3a3, a3
    bne.s   .bad
    cmp.l   #$a4a4a4a4, a4
    bne.s   .bad
    cmp.l   #$a5a5a5a5, a5
    bne.s   .bad

    moveq.l #0, d0
    bra.s   .done

.bad_sp:
    move.l  a6, sp
.bad:
    moveq.l #1, d0

.done:
    movem.l (sp)+, d2 - d7 / a2 - a6
    rts
