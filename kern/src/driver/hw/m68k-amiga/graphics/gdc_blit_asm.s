; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    include <hal/hw/m68k-amiga/chipset.i>


    xref _g_gdc_vp
    xref _vcpu_send_signal_boost

    xdef __gdc_blitter_irq


; The structures are checked in gdc_blit.c

; Keep in sync with gdc_priv.h
    clrso
gq_first        so.l    1       ; 4
gq_last         so.l    1       ; 4
gq_executed     so.l    1       ; 4
gq_cur          so.l    1       ; 4
gq_op           so.l    1       ; 4
gq_dst_plane    so.l    1       ; 4
gq_src_plane    so.l    1       ; 4
gq_bltcon0      so.w    1       ; 2
gq_planes       so.b    1       ; 1
gq_color        so.b    1       ; 1
gq_small_blit   so.w    1       ; 2
gq_is_ocs       so.b    1       ; 1

; Keep in sync with gdc_priv.h
cb_next         equ     0
cb_opEnd        equ     24
cb_ip           equ     28
cb_images       equ     32

; Keep in sync with gdc_priv.h
img_plane       equ     20
img_planeCount  equ     68

; Keep in sync with kpi/gd_types.h
    clrso
op_opcode       so.w    1       ; 2
op_size         so.w    1       ; 2
op_dstImageId   so.l    1       ; 4
op_srcImageId   so.l    1       ; 4
op_dstOffset    so.l    1       ; 4
op_srcOffset    so.l    1       ; 4
op_bltcon0      so.w    1       ; 2
op_bltcon1      so.w    1       ; 2
op_bltafwm      so.w    1       ; 2
op_bltalwm      so.w    1       ; 2
op_dstModulo    so.w    1       ; 2
op_srcModulo    so.w    1       ; 2
op_height       so.w    1       ; 2
op_width        so.w    1       ; 2
op_planeMask    so.b    1       ; 1
op_color        so.b    1       ; 1
op_minterm      so.b    2       ; 2
op_SIZEOF       so

; GD_OP_LINE has the same size and the other fields are at the same place as in GD_OP_BLIT
op_line_pattern equ     8
op_line_bltaptl equ     10
op_line_bltcmod equ     24      ; and bltbmod
op_line_bltamod equ     28      ; and bltdmod

GD_OP_END       equ     1
GD_OP_BLIT      equ     200
GD_OP_LINE      equ     201

IMAGE_SLOT_MASK equ     63
SIG_RETIRE      equ     0

BLTCON0_MASK    equ     $ff00   ; shift and channels
BLTCON0_SRC     equ     $0c00   ; channels A and B
BLTCON1_MASK    equ     $f002   ; shift and direction

BLTCON0_USEA_BIT    equ 11
BLTCON0_LINE_MASK   equ $f000   ; first pixel
BLTCON0_LINE        equ $0b00   ; channels A, C and D
BLTCON1_LINE_MASK   equ $f05c   ; pattern start, sign and octant
BLTCON1_LINE        equ $0001


; Limits how much work the handler does per interrupt: starting a blit and looking at a
; command count as 1. The handler triggers another interrupt if there's more to do. This
; gives other interrupts a chance to run.
BLIT_BUDGET     equ     16


; State bits
IS_LARGE_BIT        equ     0   ; the current command isn't small
HAS_EXECUTED_BIT    equ     1   ; at least one command buffer is done
HAS_STARTED_BIT     equ     2   ; at least one blit was started


;-------------------------------------------------------------------------------
; Waits until the blitter is no longer busy. The first read may return the wrong
; state on old chips.
    macro WAIT_BLITTER
    btst.b  #6, DMACONR(a5)
.\@wait:
    btst.b  #6, DMACONR(a5)
    bne.s   .\@wait
    endm


;-------------------------------------------------------------------------------
; void _gdc_blitter_irq(gfx_queue_t* _Nonnull self)
; Blitter interrupt handler. Every interrupt starts the blit for the next plane,
; then for the next command and then for the next command buffer. Everything is
; prepared while the previous blit is still running if it is a small one. See
; _gdcInitBlitter() for what small means.
;
; The application is able to change a command after the preflight. So the size of
; a command and its images are checked here. A command that refers to an image that
; doesn't exist has no effect.
;
; A blit that ends while we are still in the handler leaves an interrupt request
; behind. It is cleared before the next blit is started. So there is exactly one
; request, pending or still to come, if at least one blit was started.
;
; Register usage:
;   d2.b -> planes that are left. Bit 0 is the next plane
;   d3.b -> color bits of these planes
;   d4.w -> bltcon0 without the minterm
;   d5.w -> budget
;   d6   -> state bits
;   a0   -> pointer to the address of the next destination plane
;   a1   -> pointer to the address of the next source plane; NULL if no source
;   a2   -> graphics queue
;   a3   -> current command buffer
;   a4   -> current command
;   a5   -> CUSTOM_BASE
;
__gdc_blitter_irq:
    cargs #4+9*4, birq_self.l
    movem.l d2-d6/a2-a5, -(sp)

    lea     CUSTOM_BASE, a5
    btst.b  #6, DMACONR(a5)
    btst.b  #6, DMACONR(a5)
    bne     .done                       ; there will be another interrupt

    move.l  birq_self(sp), a2
    moveq.l #BLIT_BUDGET, d5
    moveq.l #0, d6

    ; Continue with the current command
    move.b  gq_planes(a2), d2
    beq     .next_cmd
    move.l  gq_op(a2), a4
    move.l  gq_dst_plane(a2), a0
    move.l  gq_src_plane(a2), a1
    move.w  gq_bltcon0(a2), d4
    move.b  gq_color(a2), d3
    bset    #IS_LARGE_BIT, d6           ; not known. This is the safe choice


    ; There is at least one more plane
.next_plane:
    move.l  (a0)+, d0
    move.l  a1, d1
    beq.s   .select_minterm
    move.l  (a1)+, d1
.select_minterm:
    move.b  op_minterm(a4), d4
    lsr.b   #1, d3
    bcc.s   .select_plane
    move.b  op_minterm + 1(a4), d4
.select_plane:
    lsr.b   #1, d2
    bcc.s   .next_plane

    add.l   op_dstOffset(a4), d0
    WAIT_BLITTER
    move.l  d0, BLTCPT(a5)
    move.l  d0, BLTDPT(a5)
    tst.l   d1
    beq.s   .no_source
    add.l   op_srcOffset(a4), d1
    move.l  d1, BLTBPT(a5)
    move.l  d1, BLTAPT(a5)
.start_blitter:
    move.w  d4, BLTCON0(a5)
    move.w  #INTF_BLIT, INTREQ(a5)      ; the request of the previous blit
    bset    #HAS_STARTED_BIT, d6
    tst.b   gq_is_ocs(a2)
    bne.s   .start_ocs
    move.l  op_height(a4), BLTSIZV(a5)  ; and BLTSIZH, which starts the blitter
.has_started:

    btst    #IS_LARGE_BIT, d6
    bne     .save_cmd
    subq.w  #1, d5
    tst.b   d2
    beq.s   .next_cmd
    tst.w   d5
    bgt.s   .next_plane
    bra     .out_of_budget


    ; Only a line uses channel A without having a source. The blitter changes the accumulator
    ; and the sign while it draws. So they have to be set again for every plane
.no_source:
    btst    #BLTCON0_USEA_BIT, d4
    beq.s   .start_blitter
    move.w  op_bltcon1(a4), d1
    and.w   #BLTCON1_LINE_MASK, d1
    or.w    #BLTCON1_LINE, d1
    move.w  d1, BLTCON1(a5)
    move.w  op_line_pattern(a4), BLTBDAT(a5)
    move.w  op_line_bltaptl(a4), BLTAPTL(a5)
    bra.s   .start_blitter


    ; A width of 64 and a height of 1024 turn into 0 here. This is what the blitter wants
.start_ocs:
    move.w  op_height(a4), d0
    lsl.w   #6, d0
    moveq.l #63, d1
    and.w   op_width(a4), d1
    or.w    d1, d0
    move.w  d0, BLTSIZE(a5)
    bra.s   .has_started


    ; A small blit may still be running
.next_cmd:
    moveq.l #0, d2
    tst.w   d5
    ble     .out_of_budget

    move.l  gq_cur(a2), d0
    bne.s   .has_cmdbuf
    move.l  gq_first(a2), d0
    beq     .is_idle

    move.l  d0, a3
    move.l  cb_next(a3), gq_first(a2)
    bne.s   .dequeued
    clr.l   gq_last(a2)
.dequeued:
    clr.l   cb_next(a3)
    move.l  a3, gq_cur(a2)

.has_cmdbuf:
    move.l  d0, a3


    ; Get the command. A command buffer that ends without a GD_OP_END command is
    ; treated as if it would end with one
    move.l  cb_ip(a3), a4
    move.l  cb_opEnd(a3), d0
    sub.l   a4, d0                      ; d0 := number of bytes that are left
    beq     .end_cmdbuf
    moveq.l #0, d1
    move.w  op_size(a4), d1
    beq     .end_cmdbuf
    cmp.l   d0, d1
    bhi     .end_cmdbuf
    moveq.l #3, d0
    and.w   d1, d0
    bne     .end_cmdbuf
    move.w  op_opcode(a4), d0
    cmp.w   #GD_OP_END, d0
    beq     .end_cmdbuf

    subq.w  #1, d5
    add.l   d1, cb_ip(a3)
    cmp.w   #GD_OP_BLIT, d0
    beq.s   .check_size
    cmp.w   #GD_OP_LINE, d0
    bne     .next_cmd
.check_size:
    cmp.w   #op_SIZEOF, d1
    blo     .next_cmd


    ; Get the images and the planes that all of them have
    moveq.l #IMAGE_SLOT_MASK, d0
    and.l   op_dstImageId(a4), d0
    move.l  cb_images(a3, d0.l*4), d0
    beq     .next_cmd
    move.l  d0, a0
    move.b  img_planeCount(a0), d0
    bset    d0, d2
    subq.l  #1, d2
    and.b   op_planeMask(a4), d2
    lea     img_plane(a0), a0

    sub.l   a1, a1
    move.w  op_bltcon0(a4), d4
    cmp.w   #GD_OP_LINE, op_opcode(a4)
    beq     .is_line
    and.w   #BLTCON0_MASK, d4
    move.w  d4, d0
    and.w   #BLTCON0_SRC, d0
    beq.s   .has_images

    moveq.l #IMAGE_SLOT_MASK, d0
    and.l   op_srcImageId(a4), d0
    move.l  cb_images(a3, d0.l*4), d0
    beq     .next_cmd
    move.l  d0, a1
    move.b  img_planeCount(a1), d0
    moveq.l #0, d1
    bset    d0, d1
    subq.l  #1, d1
    and.b   d1, d2
    lea     img_plane(a1), a1
.has_images:
    tst.b   d2
    beq     .next_cmd
    move.b  op_color(a4), d3


    ; Small or large? The preflight rejects a width or height of 0. But the blitter takes
    ; this for the maximum if the application changes the size later on
    bset    #IS_LARGE_BIT, d6
    moveq.l #0, d1
    move.w  gq_small_blit(a2), d1
    move.w  op_height(a4), d0
    mulu.w  op_width(a4), d0
    beq.s   .setup_blitter
    cmp.l   d1, d0
    bhi.s   .setup_blitter
    bclr    #IS_LARGE_BIT, d6


    ; Set up everything that is the same for all planes
.setup_blitter:
    cmp.w   #GD_OP_LINE, op_opcode(a4)
    beq.s   .setup_line
    move.w  op_bltcon1(a4), d0
    and.w   #BLTCON1_MASK, d0
    move.l  op_dstModulo(a4), d1        ; d1 := dstModulo | srcModulo
    WAIT_BLITTER
    move.w  d0, BLTCON1(a5)
    move.l  op_bltafwm(a4), BLTAFWM(a5) ; and BLTALWM
    move.l  d1, BLTCMOD(a5)             ; and BLTBMOD
    swap    d1
    move.l  d1, BLTAMOD(a5)             ; and BLTDMOD
    move.w  #$ffff, BLTADAT(a5)         ; the masks are applied to this if channel A is off
    bra     .next_plane


.is_line:
    and.w   #BLTCON0_LINE_MASK, d4
    or.w    #BLTCON0_LINE, d4
    bra     .has_images


.setup_line:
    moveq.l #-1, d0
    WAIT_BLITTER
    move.l  d0, BLTAFWM(a5)             ; and BLTALWM
    move.l  op_line_bltcmod(a4), BLTCMOD(a5)    ; and BLTBMOD
    move.l  op_line_bltamod(a4), BLTAMOD(a5)    ; and BLTDMOD
    move.w  #$8000, BLTADAT(a5)         ; the blitter moves this pixel along the line
    bra     .next_plane


.end_cmdbuf:
    WAIT_BLITTER
    clr.l   gq_cur(a2)
    move.l  gq_executed(a2), cb_next(a3)
    move.l  a3, gq_executed(a2)
    bset    #HAS_EXECUTED_BIT, d6
    subq.w  #1, d5
    bra     .next_cmd


.is_idle:
    ; Nothing to do anymore and the blitter isn't busy
    move.w  #INTF_BLIT, INTREQ(a5)
    bra.s   .save_planes


.out_of_budget:
    ; Make sure that there is another interrupt
    btst    #HAS_STARTED_BIT, d6
    bne.s   .save_cmd
    move.w  #INTF_SETCLR | INTF_BLIT, INTREQ(a5)

.save_cmd:
    move.l  a4, gq_op(a2)
    move.l  a0, gq_dst_plane(a2)
    move.l  a1, gq_src_plane(a2)
    move.w  d4, gq_bltcon0(a2)
    move.b  d3, gq_color(a2)
.save_planes:
    move.b  d2, gq_planes(a2)

    btst    #HAS_EXECUTED_BIT, d6
    beq.s   .done
    clr.l   -(sp)
    pea     SIG_RETIRE
    move.l  _g_gdc_vp, -(sp)
    jsr     _vcpu_send_signal_boost
    lea     12(sp), sp

.done:
    movem.l (sp)+, d2-d6/a2-a5
    rts
