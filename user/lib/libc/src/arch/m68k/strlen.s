; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    xdef _strlen


;-------------------------------------------------------------------------------
; size_t strlen(const char * _Nonnull str)
; Checks the first 8 bytes one by one because most strings are short. The rest is
; checked a long word at a time. The long words are always aligned. Thus a read may
; go past the end of the string but it never crosses into the next page.
_strlen:
    cargs str.l

    move.l  str(sp), a0

    rept 8
    tst.b   (a0)+
    beq.s   .done
    endr

    ; Round down to a long word. This checks up to 3 bytes a second time
    move.l  a0, d0
    and.w   #$fffc, d0
    move.l  d0, a0

.load_masks:
    move.l  #$01010101, a1
    move.l  #$80808080, d1

    ; Finds a long word with a byte that is 0 or >= $81
.loop:
    move.l  (a0)+, d0
    sub.l   a1, d0
    and.l   d1, d0
    beq.s   .loop

    ; Continue if none of the bytes is 0: (x - $01010101) & ~x & $80808080
    move.l  -4(a0), d1
    not.l   d1
    and.l   d1, d0
    beq.s   .load_masks

    ; Find the first 0 byte in the long word
    subq.l  #4, a0
.find_loop:
    tst.b   (a0)+
    bne.s   .find_loop

.done:
    move.l  a0, d0
    sub.l   str(sp), d0
    subq.l  #1, d0
    rts
