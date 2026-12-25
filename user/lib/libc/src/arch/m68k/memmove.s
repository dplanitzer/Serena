; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xref ___memcpy_fwd

    xdef _memmove


;-------------------------------------------------------------------------------
; void* _Nonnull memmove(void* _Nonnull dst, const void* _Nonnull src, size_t n)
; Leaves everything that can be copied front to back to __memcpy_fwd(). Copies back to
; front if the regions overlap and 'dst' is above 'src'. See memcpy() for why 'dst' is
; aligned first.
_memmove:
    cargs   dst.l, src.l, n.l

    ; Copy front to back if 'dst' is below 'src' or if the regions don't overlap. A
    ; single unsigned comparison covers both cases: dst - src >= n. The arguments are
    ; already where __memcpy_fwd() expects them
    move.l  dst(sp), d0
    sub.l   src(sp), d0
    beq.s   .done
    move.l  n(sp), d1
    cmp.l   d1, d0
    blo.s   .backward
    jmp     ___memcpy_fwd

.backward:
    move.l  dst(sp), a0
    add.l   d1, a0
    move.l  src(sp), a1
    add.l   d1, a1

    moveq   #16, d0
    cmp.l   d0, d1
    blo.s   .tail

    ; Copy 0 to 3 bytes to align the end of 'dst' to a long word
    move.w  a0, d0
    and.w   #3, d0              ; bits 16-31 are still 0
    beq.s   .aligned
    sub.l   d0, d1
.align_loop:
    move.b  -(a1), -(a0)
    subq.w  #1, d0
    bne.s   .align_loop

.aligned:
    move.l  d1, d0
    lsr.l   #4, d0
    beq.s   .tail
.loop:
    move.l  -(a1), -(a0)
    move.l  -(a1), -(a0)
    move.l  -(a1), -(a0)
    move.l  -(a1), -(a0)
    subq.l  #1, d0
    bne.s   .loop

    ; Copy the last 0 to 15 bytes. Shifts the bits 3, 2, 1 and 0 of the byte count
    ; one after the other into the carry
.tail:
    lsl.b   #5, d1
    bcc.s   .no8
    move.l  -(a1), -(a0)
    move.l  -(a1), -(a0)
.no8:
    add.b   d1, d1
    bcc.s   .no4
    move.l  -(a1), -(a0)
.no4:
    add.b   d1, d1
    bcc.s   .no2
    move.w  -(a1), -(a0)
.no2:
    add.b   d1, d1
    bcc.s   .no1
    move.b  -(a1), -(a0)
.no1:

.done:
    move.l  dst(sp), d0
    rts
