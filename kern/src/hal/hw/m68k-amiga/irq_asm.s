; SPDX-License-Identifier: MIT
;
; Copyright (c) 2025 Dietmar Planitzer
;

    include "chipset.i"
    include <hal/hw/m68k/cpu.i>
    include <hal/hw/m68k/lowmem.i>

    xref _g_irq_clock_func
    xref _g_irq_clock_arg
    xref _g_irq_key_func
    xref _g_irq_key_arg
    xref _g_irq_disk_block_func
    xref _g_irq_disk_block_arg
    xref _g_irq_blitter_func
    xref _g_irq_blitter_arg

    xref _g_vbl_handlers
    xref _g_int2_handlers
    xref _g_int6_handlers

    xref _g_sched
    xref _sched_on_any_irq
    xref __sched_switch_context
    xref __uras_start


    xdef _irq_disable
    xdef _irq_restore
    xdef _irq_enable_src
    xdef _irq_disable_src

    xdef __irq_level_1
    xdef __irq_level_2
    xdef __irq_level_3
    xdef __irq_level_4
    xdef __irq_level_5
    xdef __irq_level_6
    xdef __irq_uninitialized
    xdef __irq_spurious
    xdef __irq_level_7


; IRQ sources
IRQ_ID_CIA_B_FLAG                   equ 23
IRQ_ID_CIA_B_SP                     equ 22
IRQ_ID_CIA_B_ALARM                  equ 21
IRQ_ID_CIA_B_TIMER_B                equ 20
IRQ_ID_CIA_B_TIMER_A                equ 19

IRQ_ID_CIA_A_FLAG                   equ 18
IRQ_ID_CIA_A_SP                     equ 17
IRQ_ID_CIA_A_ALARM                  equ 16
IRQ_ID_CIA_A_TIMER_B                equ 15
IRQ_ID_CIA_A_TIMER_A                equ 14

IRQ_ID_EXTERN                       equ 13
IRQ_ID_DISK_SYNC                    equ 12
IRQ_ID_SERIAL_RBF   equ 11
IRQ_ID_AUDIO3                       equ 10
IRQ_ID_AUDIO2                       equ 9
IRQ_ID_AUDIO1                       equ 8
IRQ_ID_AUDIO0                       equ 7
IRQ_ID_BLITTER                      equ 6
IRQ_ID_VBLANK               equ 5
IRQ_ID_COPPER                       equ 4
IRQ_ID_PORTS                        equ 3
IRQ_ID_SOFT                         equ 2
IRQ_ID_DISK_BLOCK                   equ 1
IRQ_ID_SERIAL_TBE equ 0

IRQ_ID_COUNT                        equ 24


    clrso
irq_handler_next            so.l    1           ; 4
irq_handler_func            so.l    1           ; 4
irq_handler_arg             so.l    1           ; 4
irq_handler_id              so.b    1           ; 1
irq_handler_priority        so.b    1           ; 1
irq_handler_enabled         so.b    1           ; 1
irq_handler_reserved        so.b    1           ; 1
irq_handler_SIZEOF          so
    ifeq (irq_handler_SIZEOF == 16)
        fail "irq_handler structure size is incorrect."
    endif



;-------------------------------------------------------------------------------
; unsigned irq_disable(void)
; Disables all interrupts and returns the previous interrupt priority mask. Calls
; to irq_disable() may be nested by pairing them with irq_restore(). We always
; disable all interrupts because any interrupt may trigger a context switch and
; this would replace our mask with the mask of the vcpu that we switch to.
_irq_disable:
    move.w  sr, d0
    or.w    #$0700, sr
    and.l   #$0700, d0
    rts


;-------------------------------------------------------------------------------
; void irq_restore(unsigned state)
; Restores the CPU interrupt priority mask to 'state'.
_irq_restore:
    cargs ir_state.l

    move.l  ir_state(sp), d1
    and.w   #$0700, d1          ; only the IPL bits of 'state' may change the SR
    move.w  sr, d0
    and.w   #$f8ff, d0
    or.w    d1, d0
    move.w  d0, sr
    rts


;-------------------------------------------------------------------------------
; void irq_enable_src(int interruptId)
; Enables generation of the given interrupt type. This implicitly turns on the
; master IRQ switch.
; Note that we always turn on the master IRQ switch, external IRQs and the ports
; IRQs because it makes things simpler. External & ports IRQs are masked in the
; chips that are the source of an IRQ. CIA A/B chips.
_irq_enable_src:
    cargs cei_interrupt_id.l
    move.l  cei_interrupt_id(sp), d0

    moveq.l #0, d1
    bset    #0, d1

    ; handle chipset interrupts
    cmp.b   #IRQ_ID_EXTERN, d0
    bgt.s   cei_ciaa_interrupts
    lsl.w   d0, d1
    or.w    #(INTF_SETCLR | INTF_INTEN | INTF_EXTER | INTF_PORTS), d1
    move.w  d1, CUSTOM_BASE + INTENA
    bra.s   cei_done

cei_ciaa_interrupts:
    ; handle CIA A interrupts
    cmp.b   #IRQ_ID_CIA_A_FLAG, d0
    bgt.s   cei_ciab_interrupts
    sub.b   #IRQ_ID_CIA_A_TIMER_A, d0
    lsl.b   d0, d1
    bset    #ICRB_IR, d1
    move.b  d1, CIAAICR
    bra.s   cei_ciax_inten

cei_ciab_interrupts:
    ; handle CIA B interrupts
    cmp.b   #IRQ_ID_CIA_B_FLAG, d0
    bgt.s   cei_done
    sub.b   #IRQ_ID_CIA_B_TIMER_A, d0
    lsl.b   d0, d1
    bset    #ICRB_IR, d1
    move.b  d1, CIABICR
    ; fall through

cei_ciax_inten:
    ; we enabled one of the CIA IRQs. We also need to turn on the master IRQ switch
    move.w #(INTF_SETCLR | INTF_INTEN | INTF_EXTER | INTF_PORTS), d1
    move.w  d1, CUSTOM_BASE + INTENA
    ; fall through

cei_done:
    rts


;-------------------------------------------------------------------------------
; void irq_disable_src(int interruptId)
; Disables the generation of the given interrupt type. This function leaves the
; master IRQ switch enabled. It doesn't matter 'cause we turn the IRQ source off
; anyway.
_irq_disable_src:
    cargs cdi_interrupt_id.l
    move.l  cdi_interrupt_id(sp), d0

    moveq.l #0, d1
    bset    #0, d1

    ; handle chipset interrupts
    cmp.b   #IRQ_ID_EXTERN, d0
    bgt.s   cdi_ciaa_interrupts
    lsl.w   d0, d1
    bclr    #INTB_SETCLR, d1
    move.w  d1, CUSTOM_BASE+ INTENA
    bra.s   cdi_done

cdi_ciaa_interrupts:
    ; handle CIA A interrupts
    cmp.b   #IRQ_ID_CIA_A_FLAG, d0
    bgt.s   cdi_ciab_interrupts
    sub.b   #IRQ_ID_CIA_A_TIMER_A, d0
    lsl.b   d0, d1
    bclr    #ICRB_IR, d1
    move.b  d1, CIAAICR
    bra.s   cdi_done

cdi_ciab_interrupts:
    ; handle CIA B interrupts
    cmp.b   #IRQ_ID_CIA_B_FLAG, d0
    bgt.s   cdi_done
    sub.b   #IRQ_ID_CIA_B_TIMER_A, d0
    lsl.b   d0, d1
    bclr    #ICRB_IR, d1
    move.b  d1, CIABICR
    ; fall through

cdi_done:
    rts


;-------------------------------------------------------------------------------
; Marks the start of interrupt context. First disables all IRQs levels altogether
; because we do not supported nested IRQ handling to avoid complexity and issues
; with things like nested kernel stacks, debugging, etc.
;
; This is currently the same as disabling preemption. Preemption is re-enabled
; when we do the RTE. Note that the CPU has already saved the original status
; register contents on the stack. Then saves registers d0, d1, d7, a0 and a1.
; Finally increments the IRQ nesting count in the scheduler data structure to
; indicate that we are executing in the interrupt context.
;
; NOTE: the 68000 to 68040 CPUs may interrupt an interrupt handler with a higher
; level interrupt even before the first instruction of the handler has executed.
; So the higher level interrupt may come in before we were able to disable all
; IRQ levels. The 68060 implicitly protects the first instruction of a handler
; from another interrupt. The consequences of this are:
; - the instruction that disables all IRQ levels must be the first instruction of
;   every handler. Nothing may be changed before it has executed
; - irq_handler_done must not schedule or context switch if we interrupted another
;   handler. See there
    macro ENTER_IRQ_CTX
    or.w    #$0700, sr      ; equivalent to DISABLE_INTERRUPTS
    movem.l d0 - d1 / d7 / a0 - a1, -(sp)
    move.l  _g_sched, a0
    addq.b  #1, sched_irq_nest_count(a0)
    endm


;------------------------
; Iterates over and executes shared interrupt handlers
; INPUT: a0 -> pointer to first irq_handler_t
    align 4
__irq_run_handlers:
    move.l  a2, -(sp)
    move.l  a0, a2
    tst.l   a2      ; movea.l doesn't set the CC flags
    beq     .done

.loop:
    lea.l   irq_handler_func(a2), a0
    tst.b   irq_handler_enabled(a2)
    beq     .next_iter
    move.l  irq_handler_arg(a2), -(sp)
    move.l  (a0), a1
    jsr     (a1)
    addq.w  #4, sp

.next_iter:
    movea.l (a2), a2
    tst.l   a2      ; movea.l doesn't set the CC flags
    bne     .loop

.done:
    move.l  (sp)+, a2
    rts


;-------------------------------------------------------------------------------
; Uninitialized interrupt vector, spurious interrupt and level 7 (NMI) handlers.
; A device that returned the uninitialized vector, a bus error during the
; interrupt acknowledge cycle or a NMI (nothing on the Amiga generates one in
; normal operation) aren't fatal. Just ignore them and resume the interrupted
; code
    align 4
__irq_uninitialized:
__irq_spurious:
__irq_level_7:
    rte


;-------------------------------------------------------------------------------
; Level 1 IRQ handler
    align 4
__irq_level_1:
    ENTER_IRQ_CTX

    move.w  CUSTOM_BASE + INTREQR, d7
    and.w   CUSTOM_BASE + INTENAR, d7  ; only handle enabled IRQ sources

    btst    #INTB_TBE, d7
    beq.s   irq_handler_dskblk
;    CALL_IRQ_HANDLERS irc_handlers_SERIAL_TRANSMIT_BUFFER_EMPTY
    move.w  #INTF_TBE, CUSTOM_BASE + INTREQ

irq_handler_dskblk:
    btst    #INTB_DSKBLK, d7
    beq.s   irq_handler_soft
    move.l  _g_irq_disk_block_arg, -(sp)
    move.l  _g_irq_disk_block_func, a0
    jsr     (a0)
    addq.w  #4, sp
    move.w  #INTF_DSKBLK, CUSTOM_BASE + INTREQ

irq_handler_soft:
    btst    #INTB_SOFT, d7
    beq     irq_handler_done
;    CALL_IRQ_HANDLERS irc_handlers_SOFT
    move.w  #INTF_SOFT, CUSTOM_BASE + INTREQ
    bra     irq_handler_done

;-------------------------------------------------------------------------------
; Level 2 IRQ handler (CIA A)
    align 4
__irq_level_2:
    ENTER_IRQ_CTX

    move.b  CIAAICR, d7     ; implicitly acknowledges CIA A IRQs

    btst    #ICRB_TA, d7
    beq.s   irq_handler_ciaa_tb
;    CALL_IRQ_HANDLERS irc_handlers_CIA_A_TIMER_A
    nop

irq_handler_ciaa_tb:
    btst    #ICRB_TB, d7
    beq.s   irq_handler_ciaa_alarm
    pea     20(sp)              ; d0 - d1 / d7 / a0 - a1
    move.l  _g_irq_clock_arg, -(sp)
    move.l  _g_irq_clock_func, a0
    jsr     (a0)
    addq.w  #8, sp

irq_handler_ciaa_alarm:
    btst    #ICRB_ALRM, d7
    beq.s   irq_handler_ciaa_sp
;    CALL_IRQ_HANDLERS irc_handlers_CIA_A_ALARM
    nop

irq_handler_ciaa_sp:
    btst    #ICRB_SP, d7
    beq.s   irq_handler_ciaa_flag
    move.b  CIAASDR, d0                         ; key press handler
    move.b  #61, CIAATALO                       ; pulse KDAT low for 85us
    move.b  #0, CIAATAHI
    move.b  #%01011001, CIAACRA
    not.b   d0
    ror.b   #1,d0
    extb.l  d0
    move.l  d0, -(sp)
    move.l  _g_irq_key_arg, -(sp)
    move.l  _g_irq_key_func, a0
    jsr     (a0)
    addq.w  #8, sp
irq_wait_key_ack:
    btst.b  #0, CIAACRA
    bne.s   irq_wait_key_ack
    and.b   #%10111111, CIAACRA

irq_handler_ciaa_flag:
    btst    #ICRB_FLG, d7
    beq.s   irq_handler_ports
;    CALL_IRQ_HANDLERS irc_handlers_CIA_A_FLAG
    nop

irq_handler_ports:
    move.w  CUSTOM_BASE + INTREQR, d7
    and.w   CUSTOM_BASE + INTENAR, d7  ; only handle enabled IRQ sources
    btst    #INTB_PORTS, d7
    beq     irq_handler_done

    move.l  _g_int2_handlers, a0
    jsr     __irq_run_handlers
    move.w  #INTF_PORTS, CUSTOM_BASE + INTREQ
    bra     irq_handler_done

;-------------------------------------------------------------------------------
; Level 3 IRQ handler
    align 4
__irq_level_3:
    ENTER_IRQ_CTX

    move.w  CUSTOM_BASE + INTREQR, d7
    and.w   CUSTOM_BASE + INTENAR, d7  ; only handle enabled IRQ sources

    btst    #INTB_VERTB, d7
    beq.s   irq_handler_blitter
    move.l  _g_vbl_handlers, a0
    jsr     __irq_run_handlers
    move.w  #INTF_VERTB, CUSTOM_BASE + INTREQ

irq_handler_blitter:
    btst    #INTB_BLIT, d7
    beq.s   irq_handler_copper
    ; Acknowledge the interrupt first. The handler starts the next blit and this blit
    ; may be done before the handler returns. Its interrupt would get lost otherwise
    move.w  #INTF_BLIT, CUSTOM_BASE + INTREQ
    move.l  _g_irq_blitter_arg, -(sp)
    move.l  _g_irq_blitter_func, a0
    jsr     (a0)
    addq.w  #4, sp

irq_handler_copper:
    btst    #INTB_COPER, d7
    beq     irq_handler_done
;    CALL_IRQ_HANDLERS irc_handlers_COPPER
    move.w  #INTF_COPER, CUSTOM_BASE + INTREQ
    bra     irq_handler_done

;-------------------------------------------------------------------------------
; Level 4 IRQ handler
    align 4
__irq_level_4:
    ENTER_IRQ_CTX

    move.w  CUSTOM_BASE + INTREQR, d7
    and.w   CUSTOM_BASE + INTENAR, d7  ; only handle enabled IRQ sources

    btst    #INTB_AUD0, d7
    beq.s   irq_handler_audio1
;    CALL_IRQ_HANDLERS irc_handlers_AUDIO0
    move.w  #INTF_AUD0, CUSTOM_BASE + INTREQ

irq_handler_audio1:
    btst    #INTB_AUD1, d7
    beq.s   irq_handler_audio2
;    CALL_IRQ_HANDLERS irc_handlers_AUDIO1
    move.w  #INTF_AUD1, CUSTOM_BASE + INTREQ

irq_handler_audio2:
    btst    #INTB_AUD2, d7
    beq.s   irq_handler_audio3
;    CALL_IRQ_HANDLERS irc_handlers_AUDIO2
    move.w  #INTF_AUD2, CUSTOM_BASE + INTREQ

irq_handler_audio3:
    btst    #INTB_AUD3, d7
    beq     irq_handler_done
;    CALL_IRQ_HANDLERS irc_handlers_AUDIO3
    move.w  #INTF_AUD3, CUSTOM_BASE + INTREQ
    bra     irq_handler_done

;-------------------------------------------------------------------------------
; Level 5 IRQ handler
    align 4
__irq_level_5:
    ENTER_IRQ_CTX

    move.w  CUSTOM_BASE + INTREQR, d7
    and.w   CUSTOM_BASE + INTENAR, d7  ; only handle enabled IRQ sources

    btst    #INTB_RBF, d7
    beq.s   irq_handler_dsksync
;    CALL_IRQ_HANDLERS irc_handlers_SERIAL_RECEIVE_BUFFER_FULL
    move.w  #INTF_RBF, CUSTOM_BASE + INTREQ

irq_handler_dsksync:
    btst    #INTB_DSKSYN, d7
    beq     irq_handler_done
;    CALL_IRQ_HANDLERS irc_handlers_DISK_SYNC
    move.w  #INTF_DSKSYN, CUSTOM_BASE + INTREQ
    bra     irq_handler_done

;-------------------------------------------------------------------------------
; Level 6 IRQ handler (CIA B)
    align 4
__irq_level_6:
    ENTER_IRQ_CTX

    move.b  CIABICR, d7     ; implicitly acknowledges CIA B IRQs

    btst    #ICRB_TA, d7
    beq.s   irq_handler_ciab_tb
;    CALL_IRQ_HANDLERS irc_handlers_CIA_B_TIMER_A
    nop

irq_handler_ciab_tb:
    btst    #ICRB_TB, d7
    beq.s   irq_handler_ciab_alarm
;    CALL_IRQ_HANDLERS irc_handlers_CIA_B_TIMER_B
    nop

irq_handler_ciab_alarm:
    btst    #ICRB_ALRM, d7
    beq.s   irq_handler_ciab_sp
;    CALL_IRQ_HANDLERS irc_handlers_CIA_B_ALARM
    nop

irq_handler_ciab_sp:
    btst    #ICRB_SP, d7
    beq.s   irq_handler_ciab_flag
;    CALL_IRQ_HANDLERS irc_handlers_CIA_B_SP
    nop

irq_handler_ciab_flag:
    btst    #ICRB_FLG, d7
    beq.s   irq_handler_exter
;    CALL_IRQ_HANDLERS irc_handlers_CIA_B_FLAG
    nop

irq_handler_exter:
    move.w  CUSTOM_BASE + INTREQR, d7
    and.w   CUSTOM_BASE + INTENAR, d7  ; only handle enabled IRQ sources
    btst    #INTB_EXTER, d7
    beq.s   irq_handler_done

    move.l  _g_int6_handlers, a0
    jsr     __irq_run_handlers
    move.w  #INTF_EXTER, CUSTOM_BASE + INTREQ

    ; FALL THROUGH


;-----------------------------------------------------------------------
; IRQ done
; check whether we should do a context switch. If not then just do a rte.
; Otherwise do the context switch which will implicitly do the rte.
;
; Just do a rte if we interrupted another interrupt handler before it was able to
; execute its first instruction (see ENTER_IRQ_CTX). That handler will run next
; and it takes care of the scheduling. Doing a context switch here would leave the
; other handler behind on the kernel stack of the vcpu that we switch away from.
; We know that we interrupted another handler if the IRQ level in the saved SR is
; not 0: irq_disable() and preempt_disable() always disable all IRQ levels and
; thus no other code ever runs with just some of the IRQ levels disabled.
irq_handler_done:
    move.l  _g_sched, a0
    subq.b  #1, sched_irq_nest_count(a0)

    move.w  20(sp), d0          ; saved SR; d0 - d1 / d7 / a0 - a1
    and.w   #$0700, d0
    bne.s   irq_handler_done_nested

    RESTART_USER_ATOMIC 22      ; saved PC

    pea     20(sp)              ; d0 - d1 / d7 / a0 - a1
    move.l  a0, -(sp)
    jsr     _sched_on_any_irq
    addq.l  #8, sp

    move.l  _g_sched, a0
    btst    #CSWB_SIGNAL_SWITCH, sched_csw_signals(a0)
    movem.l (sp)+, d0 - d1 / d7 / a0 - a1
    bne.l   __sched_switch_context
    rte

irq_handler_done_nested:
    movem.l (sp)+, d0 - d1 / d7 / a0 - a1
    rte
