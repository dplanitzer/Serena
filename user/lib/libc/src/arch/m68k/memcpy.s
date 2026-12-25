; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xdef _memcpy
    xdef ___memcpy_fwd


;-------------------------------------------------------------------------------
; void* _Nonnull memcpy(void* _Nonnull _Restrict dst, const void* _Nonnull _Restrict src, size_t n)
; void __memcpy_fwd(void* _Nonnull dst, const void* _Nonnull src, size_t n)
; Copies front to back and never writes to a source byte that it hasn't read yet
; if 'dst' < 'src'. memmove() relies on this. A 68020 or better can access words and
; long words at any address. However an aligned access is faster. That's why 'dst' is
; aligned first if there's enough to copy.
_memcpy:
___memcpy_fwd:
    cargs   dst.l, src.l, n.l

    move.l  dst(sp), a0
    move.l  src(sp), a1
    move.l  n(sp), d0

    moveq   #16, d1
    cmp.l   d1, d0
    blo.s   .tail

    ; Copy 1 to 3 bytes to align 'dst' to a long word
    move.w  a0, d1
    neg.w   d1
    and.w   #3, d1              ; bits 16-31 are still 0
    beq.s   .aligned
    sub.l   d1, d0
.align_loop:
    move.b  (a1)+, (a0)+
    subq.w  #1, d1
    bne.s   .align_loop

.aligned:
    move.l  d0, d1
    lsr.l   #4, d1
    beq.s   .tail
.loop:
    move.l  (a1)+, (a0)+
    move.l  (a1)+, (a0)+
    move.l  (a1)+, (a0)+
    move.l  (a1)+, (a0)+
    subq.l  #1, d1
    bne.s   .loop

    ; Copy the last 0 to 15 bytes. Shifts the bits 3, 2, 1 and 0 of the byte count
    ; one after the other into the carry
.tail:
    lsl.b   #5, d0
    bcc.s   .no8
    move.l  (a1)+, (a0)+
    move.l  (a1)+, (a0)+
.no8:
    add.b   d0, d0
    bcc.s   .no4
    move.l  (a1)+, (a0)+
.no4:
    add.b   d0, d0
    bcc.s   .no2
    move.w  (a1)+, (a0)+
.no2:
    add.b   d0, d0
    bcc.s   .no1
    move.b  (a1)+, (a0)+
.no1:

    move.l  dst(sp), d0
    rts
