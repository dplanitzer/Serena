; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xdef _memset


;-------------------------------------------------------------------------------
; void* _Nonnull memset(void* _Nonnull dst, int c, size_t n)
; A 68020 or better can write words and long words to any address. However an aligned
; write is faster. That's why 'dst' is aligned first if there's enough to fill.
_memset:
    cargs   dst.l, c.l, n.l

    move.l  dst(sp), a0
    move.l  n(sp), d1

    ; Replicate the byte to all 4 bytes of d0. Nothing to do if 'c' is 0
    move.l  c(sp), d0
    beq.s   .replicated
    lsl.w   #8, d0
    move.b  c+3(sp), d0
    move.w  d0, a1
    swap    d0
    move.w  a1, d0
.replicated:

    cmp.l   #32, d1
    blo.s   .tail

    lea     -32(a0, d1.l), a1   ; last address at which 32 bytes still fit

    ; Write 4 bytes to the unaligned address and then round up to a long word. Bytes
    ; that are covered by this and the next write are simply written twice
    move.l  d0, (a0)+
    move.l  a0, d1
    and.w   #$fffc, d1
    move.l  d1, a0

    move.l  a1, d1
    sub.l   a0, d1              ; bits 0-4 are the number of bytes left after the loop
    bra.s   .loop_test
.loop:
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
.loop_test:
    cmp.l   a0, a1
    bhs.s   .loop

    ; Write the last 0 to 31 bytes. Shifts the bits 4, 3, 2, 1 and 0 of the byte count
    ; one after the other into the carry
.tail:
    lsl.b   #4, d1
    bcc.s   .no16
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
    move.l  d0, (a0)+
.no16:
    add.b   d1, d1
    bcc.s   .no8
    move.l  d0, (a0)+
    move.l  d0, (a0)+
.no8:
    add.b   d1, d1
    bcc.s   .no4
    move.l  d0, (a0)+
.no4:
    add.b   d1, d1
    bcc.s   .no2
    move.w  d0, (a0)+
.no2:
    add.b   d1, d1
    bcc.s   .no1
    move.b  d0, (a0)+
.no1:

    move.l  dst(sp), d0
    rts
