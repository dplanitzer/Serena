; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

    include <hal/hw/m68k-amiga/chipset.i>


    xref _IOHIDDevice_Signal

    xdef __AmiPort_ReadState
    xdef __AmiPort_OnVerticalBlank


; Keep in sync with AmiPort.h
    clrso
ap_joydat       so.l    1       ; 4
ap_mask         so.l    1       ; 4
ap_state        so.l    1       ; 4
ap_device       so.l    1       ; 4


;-------------------------------------------------------------------------------
; Reads the current state of the digital inputs. See AmiPort.h for the format of
; the state.
; INPUT:  a0 -> pointer to ami_port_t
; OUTPUT: d0 -> state
; TRASHES: a1
    macro READ_PORT_STATE
    move.l  ap_joydat(a0), a1
    move.w  (a1), d0
    swap    d0
    move.w  CUSTOM_BASE + POTGOR, d0
    move.b  CIAAPRA, d0
    and.l   ap_mask(a0), d0
    endm


;-------------------------------------------------------------------------------
; uint32_t _AmiPort_ReadState(const ami_port_t* _Nonnull self)
; Returns the current state of the digital inputs.
;
__AmiPort_ReadState:
    cargs rs_self.l
    move.l  rs_self(sp), a0
    READ_PORT_STATE
    rts


;-------------------------------------------------------------------------------
; void _AmiPort_OnVerticalBlank(ami_port_t* _Nonnull self)
; Vertical blank interrupt handler. Runs on every frame. Does nothing if none of
; the inputs has changed since the last frame.
;
__AmiPort_OnVerticalBlank:
    cargs vb_self.l
    move.l  vb_self(sp), a0
    READ_PORT_STATE
    cmp.l   ap_state(a0), d0
    beq.s   .done

    move.l  d0, ap_state(a0)
    move.l  ap_device(a0), -(sp)
    jsr     _IOHIDDevice_Signal
    addq.l  #4, sp
.done:
    rts
