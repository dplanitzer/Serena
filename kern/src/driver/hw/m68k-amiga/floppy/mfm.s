; SPDX-License-Identifier: MIT
;
; Copyright (c) 2026 Dietmar Planitzer
;

; MFM stores a clock bit in front of every data bit. A MFM long word looks like
; this (c: clock bit, d: data bit):
;
;   cdcdcdcd cdcdcdcd cdcdcdcd cdcdcdcd
;
; The Amiga disk format splits every block of data into two halves: the first half
; stores the odd numbered bits (31, 29, ..., 1) of all long words and the second
; half stores the even numbered bits (30, 28, ..., 0) of all long words.
;
; All functions here process long words. A size of 0 is allowed and does nothing.
; The maximum size is 65535 long words because the loops are based on dbra.

MFM_DATA_BITS   equ $55555555
MFM_CLOCK_BITS  equ $aaaaaaaa


    xdef _mfm_decode_bits
    xdef _mfm_decode_bits_checksum
    xdef _mfm_encode_bits
    xdef _mfm_adj_clock_bits
    xdef _mfm_checksum


;-------------------------------------------------------------------------------
; void mfm_decode_bits(const uint32_t* _Nonnull input, uint32_t* _Nonnull output, size_t data_size)
; Decodes 2 * 'data_size' MFM long words to 'data_size' long words.
;
_mfm_decode_bits:
    inline
    cargs #4+3*4, db_input.l, db_output.l, db_data_size.l
        movem.l d2-d3/a2, -(sp)

        move.l  db_input(sp), a0                ; a0 := odd bits
        move.l  db_output(sp), a1
        move.l  db_data_size(sp), d1
        lea     (a0, d1.l*4), a2                ; a2 := even bits
        move.l  #MFM_DATA_BITS, d3
        bra.s   .next

.loop:
        move.l  (a0)+, d0
        move.l  (a2)+, d2
        and.l   d3, d0
        and.l   d3, d2
        add.l   d0, d0                          ; move the odd bits back to their original position
        or.l    d2, d0
        move.l  d0, (a1)+
.next:
        dbra    d1, .loop

        movem.l (sp)+, d2-d3/a2
        rts
    einline


;-------------------------------------------------------------------------------
; uint32_t mfm_decode_bits_checksum(const uint32_t* _Nonnull input, uint32_t* _Nonnull output, size_t data_size)
; Same as mfm_decode_bits() but also returns the checksum of the 2 * 'data_size'
; MFM long words. Reads the input just once, which is faster than calling
; mfm_decode_bits() and mfm_checksum() since the input is stored in chip RAM.
;
_mfm_decode_bits_checksum:
    inline
    cargs #4+4*4, dbc_input.l, dbc_output.l, dbc_data_size.l
        movem.l d2-d4/a2, -(sp)

        move.l  dbc_input(sp), a0               ; a0 := odd bits
        move.l  dbc_output(sp), a1
        move.l  dbc_data_size(sp), d1
        lea     (a0, d1.l*4), a2                ; a2 := even bits
        move.l  #MFM_DATA_BITS, d3
        moveq.l #0, d0                          ; d0 := checksum
        bra.s   .next

.loop:
        move.l  (a0)+, d4
        move.l  (a2)+, d2
        and.l   d3, d4
        and.l   d3, d2
        eor.l   d4, d0
        eor.l   d2, d0
        add.l   d4, d4                          ; move the odd bits back to their original position
        or.l    d2, d4
        move.l  d4, (a1)+
.next:
        dbra    d1, .loop

        movem.l (sp)+, d2-d4/a2
        rts
    einline


;-------------------------------------------------------------------------------
; void mfm_encode_bits(const uint32_t* _Nonnull input, uint32_t* _Nonnull output, size_t data_size)
; Encodes 'data_size' long words to 2 * 'data_size' MFM long words. All clock bits
; are set to 0. Use mfm_adj_clock_bits() to generate the correct clock bits.
;
_mfm_encode_bits:
    inline
    cargs #4+3*4, eb_input.l, eb_output.l, eb_data_size.l
        movem.l d2-d3/a2, -(sp)

        move.l  eb_input(sp), a0
        move.l  eb_output(sp), a1               ; a1 := odd bits
        move.l  eb_data_size(sp), d1
        lea     (a1, d1.l*4), a2                ; a2 := even bits
        move.l  #MFM_DATA_BITS, d3
        bra.s   .next

.loop:
        move.l  (a0)+, d0
        move.l  d0, d2
        lsr.l   #1, d0
        and.l   d3, d2
        and.l   d3, d0
        move.l  d0, (a1)+
        move.l  d2, (a2)+
.next:
        dbra    d1, .loop

        movem.l (sp)+, d2-d3/a2
        rts
    einline


;-------------------------------------------------------------------------------
; void mfm_adj_clock_bits(uint32_t* _Nonnull data, size_t data_size)
; Generates the clock bits for 'data_size' MFM long words. A clock bit is 1 if the
; data bits on both sides of it are 0; otherwise it is 0. Existing clock bits are
; ignored and replaced. Expects that there is a 16bit MFM word in front of 'data'
; because its last data bit determines the first clock bit in 'data'.
;
; The X flag carries the last data bit of a long word over to the next long word.
; Thus no instruction in the loop other than the roxr may change the X flag.
;
_mfm_adj_clock_bits:
    inline
    cargs #4+3*4, acb_data.l, acb_data_size.l
        movem.l d2-d4, -(sp)

        move.l  acb_data(sp), a0
        move.l  acb_data_size(sp), d1
        move.l  #MFM_DATA_BITS, d3
        move.l  #MFM_CLOCK_BITS, d4
        move.w  -2(a0), d0
        lsr.w   #1, d0                          ; X := last data bit in front of 'data'
        bra.s   .next

.loop:
        move.l  (a0), d0
        and.l   d3, d0                          ; d0 := data bits
        move.l  d0, d2
        rol.l   #1, d2                          ; d2 := data bit to the right of each clock bit (bit #31 of d0 is always 0)
        or.l    d0, d2
        roxr.l  #1, d0                          ; d0 := data bit to the left of each clock bit; X := last data bit
        or.l    d0, d2                          ; d2 := data bits and inverted clock bits
        eor.l   d4, d2
        move.l  d2, (a0)+
.next:
        dbra    d1, .loop

        movem.l (sp)+, d2-d4
        rts
    einline


;-------------------------------------------------------------------------------
; uint32_t mfm_checksum(const uint32_t* _Nonnull input, size_t data_size)
; Returns the checksum of 'data_size' MFM long words. This is the exclusive-or of
; all long words without the clock bits.
;
_mfm_checksum:
    inline
    cargs cs_saved_d2.l, cs_input.l, cs_data_size.l
        move.l  d2, -(sp)

        move.l  cs_input(sp), a0
        move.l  cs_data_size(sp), d1
        moveq.l #0, d0
        bra.s   .next

.loop:
        move.l  (a0)+, d2
        eor.l   d2, d0
.next:
        dbra    d1, .loop

        and.l   #MFM_DATA_BITS, d0
        move.l  (sp)+, d2
        rts
    einline
