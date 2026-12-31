; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    include <hal/hw/m68k-amiga/chipset.i>


    xref _IOHIDDevice_Signal

    xdef __AmiPaddle_OnVerticalBlank


; Number of frames that are averaged to produce a position. Must be a power of 2
; and not bigger than 128
SAMPLE_SHIFT    equ 1
SAMPLE_COUNT    equ (1<<SAMPLE_SHIFT)

; JOYxDAT bits: left (9) and right (1) paddle button
BUTTONS_MASK    equ $0202


; Keep in sync with paddle_input in AmiPaddle.c
    clrso
pi_potdat       so.l    1       ; 4
pi_joydat       so.l    1       ; 4
pi_device       so.l    1       ; 4
pi_y            so.b    1       ; 1     state bits 31-24
pi_x            so.b    1       ; 1     state bits 23-16
pi_buttons      so.w    1       ; 2     state bits 15-0
pi_sum_x        so.w    1       ; 2
pi_sum_y        so.w    1       ; 2
pi_frames       so.b    1       ; 1
pi_reserved     so.b    1       ; 1


;-------------------------------------------------------------------------------
; Updates the position of an axis, but only if it differs by more than 1 count
; from the current one. All potentiometers jitter and we don't want to report this
; as a movement. The end positions are always accepted to ensure that they can be
; reached.
; \1 INPUT: field of the axis (pi_x or pi_y)
; INPUT: a0 -> pointer to paddle_input
; INPUT: d0 -> new position (word, 0 - 255)
; TRASHES: d2
    macro UPDATE_AXIS
    moveq.l #0, d2
    move.b  \1(a0), d2
    sub.w   d0, d2
    addq.w  #1, d2
    cmp.w   #2, d2              ; -1, 0, 1 -> 0, 1, 2
    bhi.s   .\@accept
    tst.b   d0
    beq.s   .\@accept
    cmp.b   #255, d0
    bne.s   .\@keep
.\@accept:
    move.b  d0, \1(a0)
.\@keep:
    endm


;-------------------------------------------------------------------------------
; void _AmiPaddle_OnVerticalBlank(struct paddle_input* _Nonnull self)
; Vertical blank interrupt handler. Runs on every frame. Must run before AmiPotgo
; starts the counters again. Signals the HID manager if a button or the averaged
; position has changed.
;
__AmiPaddle_OnVerticalBlank:
    cargs #4+4, vb_self.l
    move.l  d2, -(sp)
    move.l  vb_self(sp), a0
    move.l  pi_y(a0), d1                    ; d1 := old state


    ; Buttons
    move.l  pi_joydat(a0), a1
    move.w  (a1), d0
    and.w   #BUTTONS_MASK, d0
    move.w  d0, pi_buttons(a0)


    ; Position. The counters are not valid in the first frame because nobody has
    ; started them yet. 'pi_frames' is 0 in this case
    tst.b   pi_frames(a0)
    beq.s   .restart

    move.l  pi_potdat(a0), a1
    move.w  (a1), d0
    moveq.l #0, d2
    move.b  d0, d2
    add.w   d2, pi_sum_x(a0)
    lsr.w   #8, d0
    add.w   d0, pi_sum_y(a0)
    subq.b  #1, pi_frames(a0)
    bne.s   .check

    move.w  pi_sum_x(a0), d0
    lsr.w   #SAMPLE_SHIFT, d0
    UPDATE_AXIS pi_x
    move.w  pi_sum_y(a0), d0
    lsr.w   #SAMPLE_SHIFT, d0
    UPDATE_AXIS pi_y

.restart:
    clr.w   pi_sum_x(a0)
    clr.w   pi_sum_y(a0)
    move.b  #SAMPLE_COUNT, pi_frames(a0)


.check:
    cmp.l   pi_y(a0), d1
    beq.s   .done
    move.l  pi_device(a0), -(sp)
    jsr     _IOHIDDevice_Signal
    addq.l  #4, sp

.done:
    move.l  (sp)+, d2
    rts
