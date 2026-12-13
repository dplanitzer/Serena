;
;  machine/hw/m68k/cpu_unimpl_int_060.s
;  kernel
;
;  Created by Dietmar Planitzer on 12/13/26.
;  Copyright © 2026 Dietmar Planitzer. All rights reserved.
;


;
; MC68060 Unimplemented Integer Instruction exception handler (vector 61).
;
; The MC68060 doesn't implement the 64 bit forms of the long word multiply and
; divide instructions:
;   MULU.L / MULS.L <ea>,Dh:Dl     32 x 32 -> 64
;   DIVU.L / DIVS.L <ea>,Dr:Dq     64 / 32 -> 32 remainder, 32 quotient
; The 32 bit forms are implemented in hardware. This handler emulates the 64 bit
; forms with the existing software routines (_mul_ui32_64, _divmodu64 and
; _divmods64) and then continues after the instruction. Everything else that
; ends up here (CAS2, CHK2, CMP2, MOVEP, misaligned CAS, unsupported addressing
; modes) is passed on to the generic CPU exception handler.
;
; This handler is only installed on MC68060 systems (see reset_asm.s). Earlier
; CPUs keep the generic handler in vector 61.
;
; Supported <ea> modes: Dn, (An), (An)+, -(An), (d16,An), (d8,An,Xn),
; (xxx).W, (xxx).L, (d16,PC), (d8,PC,Xn) and #imm. (An)+ and -(An) with A7
; are only supported in user mode. Full format extension words aren't supported.
;
; Exception stack frame on entry (format $0, MC68060UM):
;   SR, PC of the unimplemented instruction, format/vector offset
;

    include "lowmem.i"

    xref __mul_ui32_64
    xref __divmodu64
    xref __divmods64
    xref __cpu_exception

    xdef __cpu_unimpl_integer_060


; Layout of the saved state. a6 points to it while the handler runs
uie_regs        equ     0       ; d0 - d7, a0 - a6 (movem.l)
uie_sr          equ     60      ; exception frame: SR
uie_pc          equ     62      ; exception frame: PC of the unimplemented instruction
uie_fv          equ     66      ; exception frame: format / vector offset
uie_SIZEOF      equ     68      ; a6 + uie_SIZEOF is the SSP before the exception

; Condition code bits
CCR_X           equ     $10
CCR_N           equ     $08
CCR_Z           equ     $04
CCR_V           equ     $02
CCR_C           equ     $01

; Vector number of the zero divide exception
VEC_ZERO_DIV    equ     5


;-------------------------------------------------------------------------------
; Unimplemented Integer Instruction exception handler
__cpu_unimpl_integer_060:
    movem.l d0-d7/a0-a6, -(sp)
    move.l  sp, a6

    move.l  uie_pc(a6), a5          ; a5 = address of the instruction
    move.w  (a5), d7                ; d7 = operation word
    move.w  2(a5), d6               ; d6 = extension word
    lea     4(a5), a4               ; a4 = next extension word

    ; MULx.L is $4C00 | <ea> and DIVx.L is $4C40 | <ea>
    move.w  d7, d0
    and.w   #$ff80, d0
    cmp.w   #$4c00, d0
    bne     .unsupported

    ; extension word: 0 lll s z 0000000 hhh. z = 1 is the 64 bit form
    move.w  d6, d0
    and.w   #$87f8, d0
    cmp.w   #$0400, d0
    bne     .unsupported

    bsr     __uie_get_operand       ; d5 = source operand; a4 points past the instruction
    tst.l   d0
    bne     .unsupported

    move.w  d6, d4
    rol.w   #4, d4
    and.w   #7, d4                  ; d4 = Dl / Dq register number
    move.w  d6, d3
    and.w   #7, d3                  ; d3 = Dh / Dr register number

    btst    #6, d7
    bne     .div


    ; 32 x 32 -> 64 multiplication
    move.l  d5, d0
    move.l  0(a6,d4.w*4), d1
    bsr     __mul_ui32_64           ; d0:d1 = source * Dl (unsigned); preserves d2 - d4

    btst    #11, d6
    beq     .mul_store
    ; signed: x * y = ux * uy - (x < 0 ? uy << 32 : 0) - (y < 0 ? ux << 32 : 0)
    tst.l   d5
    bpl     .mul_1
    sub.l   0(a6,d4.w*4), d0
.mul_1:
    tst.l   0(a6,d4.w*4)
    bpl     .mul_store
    sub.l   d5, d0

.mul_store:
    move.l  d0, 0(a6,d3.w*4)        ; Dh = high long
    move.l  d1, 0(a6,d4.w*4)        ; Dl = low long

    moveq   #0, d2                  ; d2 = new N, Z, V, C flags
    tst.l   d0
    bpl     .mul_2
    or.b    #CCR_N, d2
.mul_2:
    or.l    d1, d0
    bne     .done
    or.b    #CCR_Z, d2
    bra     .done


    ; 64 / 32 -> 32r:32q division
.div:
    tst.l   d5
    beq     .zero_divide

    ; local variables: iu64_t dividend_divisor[2] at 0, quotient at 16, remainder at 24
    lea     -32(sp), sp
    move.l  0(a6,d3.w*4), 0(sp)     ; dividend high long = Dr
    move.l  0(a6,d4.w*4), 4(sp)     ; dividend low long = Dq
    moveq   #0, d0
    btst    #11, d6
    beq     .div_1
    tst.l   d5
    bpl     .div_1
    moveq   #-1, d0                 ; signed: sign extend the divisor
.div_1:
    move.l  d0, 8(sp)               ; divisor high long
    move.l  d5, 12(sp)              ; divisor low long

    pea     24(sp)                  ; remainder
    pea     16+4(sp)                ; quotient
    pea     0+8(sp)                 ; dividend_divisor
    btst    #11, d6
    bne     .div_signed
    jsr     __divmodu64
    bra     .div_2
.div_signed:
    jsr     __divmods64
.div_2:
    lea     12(sp), sp

    ; the quotient has to fit in 32 bits. Otherwise V is set and the operands
    ; are left unchanged
    move.l  16(sp), d0              ; quotient high long
    move.l  20(sp), d1              ; quotient low long
    btst    #11, d6
    beq     .div_3
    tst.l   d1                      ; signed: the high long must be the sign extension of the low long
    smi     d2
    extb.l  d2
    cmp.l   d2, d0
    bra     .div_4
.div_3:
    tst.l   d0                      ; unsigned: the high long must be 0
.div_4:
    bne     .div_overflow

    move.l  28(sp), 0(a6,d3.w*4)    ; Dr = remainder
    move.l  d1, 0(a6,d4.w*4)        ; Dq = quotient (wins if Dr == Dq)
    lea     32(sp), sp

    moveq   #0, d2                  ; d2 = new N, Z, V, C flags
    tst.l   d1
    bpl     .div_5
    or.b    #CCR_N, d2
.div_5:
    tst.l   d1
    bne     .done
    or.b    #CCR_Z, d2
    bra     .done

.div_overflow:
    lea     32(sp), sp
    moveq   #CCR_V, d2


    ; Update the condition codes (X is unaffected), continue after the
    ; instruction and return
.done:
    move.b  uie_sr+1(a6), d0
    and.b   #CCR_X, d0
    or.b    d2, d0
    move.b  d0, uie_sr+1(a6)
    move.l  a4, uie_pc(a6)
    movem.l (sp)+, d0-d7/a0-a6
    rte


    ; Turn the format $0 frame into the format $2 frame of a zero divide
    ; exception and continue with the zero divide exception handler. The $2
    ; frame is 4 bytes larger. Move the saved state down by 4 bytes to make room
.zero_divide:
    subq.l  #4, sp
    move.l  a6, a0
    move.l  sp, a1
    moveq   #(uie_SIZEOF/4)-1, d0
.zd_1:
    move.l  (a0)+, (a1)+
    dbra    d0, .zd_1

    move.l  a4, uie_pc(sp)                      ; PC of the next instruction
    move.w  #$2000 | (VEC_ZERO_DIV*4), uie_fv(sp)
    move.l  a5, uie_SIZEOF(sp)                  ; address of the faulted instruction
    and.b   #~CCR_C, uie_sr+1(sp)               ; C is cleared
    movem.l (sp)+, d0-d7/a0-a6
    move.l  CPU_VECTORS_BASE+(VEC_ZERO_DIV*4), -(sp)
    rts                                         ; jump to the zero divide handler


    ; Not an instruction that we emulate. Pass it on to the generic handler
.unsupported:
    movem.l (sp)+, d0-d7/a0-a6
    jmp     __cpu_exception


;-------------------------------------------------------------------------------
; Fetches the 32 bit source operand of the instruction.
; In:  d7 = operation word, a4 = next extension word, a6 = saved state
; Out: d0 = 0 and d5 = operand on success. a4 points past the extension words
;      d0 = -1 if the addressing mode isn't supported
; Trashes d1 - d3, a0, a1
__uie_get_operand:
    move.w  d7, d1
    and.w   #7, d1                  ; d1 = <ea> register
    move.w  d7, d2
    lsr.w   #3, d2
    and.w   #7, d2                  ; d2 = <ea> mode

    cmp.w   #7, d2
    beq     .mode7
    tst.w   d2
    beq     .dn
    cmp.w   #1, d2
    beq     .fail                   ; An isn't a valid source

    move.w  d1, d0
    addq.w  #8, d0
    bsr     __uie_get_reg           ; d0 = An
    cmp.w   #2, d2
    beq     .read
    cmp.w   #3, d2
    beq     .postinc
    cmp.w   #4, d2
    beq     .predec
    cmp.w   #5, d2
    beq     .disp16

    ; (d8,An,Xn)
    bsr     __uie_index
    tst.l   d1
    bne     .fail
    bra     .read

.dn:
    move.w  d1, d0
    bsr     __uie_get_reg
    move.l  d0, d5
    bra     .ok

.postinc:
    move.l  d0, a1                  ; a1 = address
    addq.l  #4, d0
    bsr     __uie_set_areg
    tst.l   d0
    bne     .fail
    bra     .read_a1

.predec:
    subq.l  #4, d0
    move.l  d0, a1                  ; a1 = address
    bsr     __uie_set_areg
    tst.l   d0
    bne     .fail
    bra     .read_a1

.disp16:
    move.l  d0, a1
    adda.w  (a4)+, a1
    bra     .read_a1

.mode7:
    cmp.w   #4, d1
    bhi     .fail
    beq     .imm
    cmp.w   #1, d1
    blo     .absw
    beq     .absl
    cmp.w   #2, d1
    beq     .pcdisp16

    ; (d8,PC,Xn). The PC is the address of the extension word
    move.l  a4, d0
    bsr     __uie_index
    tst.l   d1
    bne     .fail
    bra     .read

.pcdisp16:
    move.l  a4, a1                  ; the PC is the address of the extension word
    adda.w  (a4)+, a1
    bra     .read_a1

.absw:
    movea.w (a4)+, a1
    bra     .read_a1

.absl:
    movea.l (a4)+, a1
    bra     .read_a1

.imm:
    move.l  (a4)+, d5
    bra     .ok

.read:
    move.l  d0, a1
.read_a1:
    move.l  (a1), d5
.ok:
    moveq   #0, d0
    rts

.fail:
    moveq   #-1, d0
    rts


;-------------------------------------------------------------------------------
; Returns the value of a register of the interrupted context.
; In:  d0.w = register number (0 - 7: D0 - D7, 8 - 15: A0 - A7), a6 = saved state
; Out: d0 = register value
; Trashes a0
__uie_get_reg:
    cmp.w   #15, d0
    beq     .a7
    move.l  0(a6,d0.w*4), d0
    rts
.a7:
    btst    #5, uie_sr(a6)          ; S bit of the stacked SR
    bne     .ssp
    movec.l usp, a0
    move.l  a0, d0
    rts
.ssp:
    lea     uie_SIZEOF(a6), a0      ; SSP before the exception
    move.l  a0, d0
    rts


;-------------------------------------------------------------------------------
; Sets an address register of the interrupted context.
; In:  d1.w = address register number (0 - 7), d0 = value, a6 = saved state
; Out: d0 = 0 on success; -1 if it's A7 in supervisor mode
; Trashes a0
__uie_set_areg:
    cmp.w   #7, d1
    beq     .a7
    move.l  d0, 32(a6,d1.w*4)
    moveq   #0, d0
    rts
.a7:
    btst    #5, uie_sr(a6)          ; can't move the SSP because the exception frame is there
    bne     .fail
    move.l  d0, a0
    movec.l a0, usp
    moveq   #0, d0
    rts
.fail:
    moveq   #-1, d0
    rts


;-------------------------------------------------------------------------------
; Calculates a (d8,base,Xn) address with a brief format extension word.
; In:  d0 = base, a4 = extension word, a6 = saved state
; Out: d0 = address and d1 = 0 on success. a4 points past the extension word
;      d1 = -1 if it's a full format extension word
; Trashes d2, d3, a0
__uie_index:
    move.w  (a4)+, d2               ; d2 = extension word
    btst    #8, d2
    bne     .full

    move.l  d0, d3                  ; d3 = base
    move.w  d2, d0
    rol.w   #4, d0
    and.w   #15, d0                 ; d0 = Xn register number (D0 - D7, A0 - A7)
    bsr     __uie_get_reg           ; d0 = Xn
    btst    #11, d2
    bne     .1
    ext.l   d0                      ; Xn.W
.1:
    move.w  d2, d1
    rol.w   #7, d1
    and.w   #3, d1                  ; d1 = scale
    lsl.l   d1, d0
    add.l   d0, d3
    extb.l  d2                      ; d8
    add.l   d2, d3
    move.l  d3, d0
    moveq   #0, d1
    rts

.full:
    moveq   #-1, d1
    rts
