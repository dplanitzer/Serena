; SPDX-License-Identifier: MIT
;
; Copyright (c) 2021 Dietmar Planitzer
;

    include <hal/hw/m68k-amiga/chipset.i>
    include <hal/hw/m68k/cpu.i>
    include <hal/hw/m68k/lowmem.i>

    xref _cpu_non_recoverable_error
    xref _g_excpt_frame_size
    
    xdef _cpu_probe_family
    ifd BOOT_FROM_ROM
    xdef _cpu_verify_ram_4b
    endif
    xdef _cpu_guarded_read
    xdef _cpu_guarded_write
    xdef _cpu68k_as_read_byte
    xdef _cpu68k_as_write_byte
    xdef _cpu_sleep
    xdef _cpu_halt
    xdef _cpu_enable_instruction_cache
    xdef _cpu_flush_instruction_cache
    xdef _cpu_enable_branch_cache
    xdef _cpu_clear_branch_cache
    xdef _cpu060_set_pcr_bits
    xdef _usp_get
    xdef _usp_set
    xdef _usp_grow
    xdef _usp_shrink


;-------------------------------------------------------------------------------
; int cpu_get_family(void)
; Returns the CPU model identifier.
_cpu_probe_family:
    inline
        movem.l d3 / a2 - a3, -(sp)
        moveq   #CPU_FAMILY_68060, d0    ; assume a 68060 by default
        lea     CPU_VECTORS_BASE+(CPU_VEC_ILLEGAL*4), a0    ; save the default illegal instruction handler
        move.l  (a0), -(sp)
        lea     CPU_VECTORS_BASE+(CPU_VEC_LINE_F*4), a2     ; save the default line 1111 emulator handler
        move.l  (a2), -(sp)

        ; check for 68010
        lea     .is_68000_cpu(pc), a1
        move.l  a1, (a0)
        move.l  sp, a3      ; save the stack pointer for the exception handler
        dc.l    $4e7a3801   ; movec vbr, d3 (requires 68010+)

        ; check for 68020
        lea     .is_68010_cpu(pc), a1
        move.l  a1, (a0)
        move.l  sp, a3
        dc.l    $4e7a1002   ; movec cacr, d1 (requires 68020+)

        ; check for 68040
        lea     .is_68020_or_68030_cpu(pc), a1
        move.l  a1, (a0)
        move.l  sp, a3
        dc.l    $4e7a1004   ; movec itt0, d1 (requires 68040+)

        ; check for 68060
        lea     .is_68040_cpu(pc), a1
        move.l  a1, (a0)
        move.l  sp, a3
        dc.l    $4e7a1808   ; movec pcr, d1 (requires 68060+)

.done:
        move.l  (sp)+, a2   ; restore the default line 1111 emulator handler
        lea     CPU_VECTORS_BASE+(CPU_VEC_LINE_F*4), a1
        move.l  a2, (a1)
        move.l  (sp)+, a0   ; restore the default illegal instruction handler
        lea     CPU_VECTORS_BASE+(CPU_VEC_ILLEGAL*4), a1
        move.l  a0, (a1)
        movem.l (sp)+, d3 / a2 - a3
        rts

.is_68000_cpu:
        move.l  a3, sp      ; restore the stack pointer
        moveq   #CPU_FAMILY_68000, d0
        bra     .done

.is_68010_cpu:
        move.l  a3, sp
        moveq   #CPU_FAMILY_68010, d0
        bra     .done

.is_68020_cpu:
        move.l  a3, sp
        moveq   #CPU_FAMILY_68020, d0
        bra     .done

.is_68020_or_68030_cpu:
        move.l  a3, sp

        ; check for 68030
        moveq   #CPU_FAMILY_68030, d0
        lea     .is_68020_cpu(pc), a1
        move.l  a1, (a2)
        move.l  sp, a3
        dc.w    $f02f, $6200, $fffe ; pmove.w psr,-2(sp) (requires 68030+)
        move.l  a3, sp
        bra     .done

.is_68040_cpu:
        move.l  a3, sp
        moveq   #CPU_FAMILY_68040, d0
        bra     .done
    einline


;-------------------------------------------------------------------------------
; void pop_exception_stack_frame(void)
; Pops the bus error stack frame that is sitting at sp from the stack. Call this
; function as a subroutine with ssp pointing to the bottom of the exception
; stack frame right before you call this function.
; Trashes: d0, a0, a1
_pop_exception_stack_frame:
    inline
        ; pop off the return address and save it in a0
        move.l  (sp)+, a0

        ; get the exception stack frame format id
        move.w  6(sp), d0
        lsr.w   #8, d0
        lsr.w   #4, d0
        cmp.b   #$b, d0
        bgt.s   .1
        lea     _g_excpt_frame_size, a1
        move.b  (a1, d0.w), d0      ; g_excpt_frame_size is an int8_t array
        beq.s   .1                  ; size 0 -> not a valid frame format
        ext.w   d0
        ext.l   d0
        add.l   d0, sp
        jmp     (a0)
.1:
        move.l  #RGB_YELLOW, -(sp)
        jsr     _cpu_non_recoverable_error
        ; NOT REACHED
    einline


    ifd BOOT_FROM_ROM
;-------------------------------------------------------------------------------
; int cpu_verify_ram_4b(void* pSrc)
; Verifies that the 4 bytes starting at the RAM location 'pSrc' can be
; successfully read and written without bit corruption. Catches bus errors and
; returns -1 if a bus error or corrupted data is detected and 0 on success.
; Note that this function does not preserve the original values of the memory
; locations it writes to. Note that this function expects that 'pSrc' is long
; word aligned.
_cpu_verify_ram_4b:
    inline
    cargs   cvr4b_src_ptr.l

        move.l  cvr4b_src_ptr(sp), a0
        movem.l a2 - a3, -(sp)

        ; compute the address of the bus error vector and park it in a3
        movec   vbr, a3
        addq.l  #8, a3

        ; install our own bus error handler
        move.l  (a3), -(sp)
        lea     .mem_bus_error_handler(pc), a2
        move.l  a2, (a3)

        ; verify the bytes
        move.l  #$55555555, d0

        ; The nop after the store makes sure that the read really comes from
        ; memory (68060 errata I15: store/load bypass)
        move.l  d0, (a0)
        nop
        move.l  (a0), d1
        cmp.l   d0, d1
        bne.s   .failed

        move.l  #$aaaaaaaa, d0

        move.l  d0, (a0)
        nop
        move.l  (a0), d1
        cmp.l   d0, d1
        bne.s   .failed

        ; success
        moveq.l #0, d0
.done:
        move.l  (sp)+, (a3)
        movem.l (sp)+, a2 - a3
        rts

.mem_bus_error_handler:
        ; pop the exception stack frame off the stack
        jsr     _pop_exception_stack_frame(pc)

.failed:
        moveq.l #-1, d0
        bra.s   .done
    einline
    endif ; BOOT_FROM_ROM


;-------------------------------------------------------------------------------
; int cpu_guarded_read(void* src, void* buffer, size_t buffer_size)
; Reads the bytes starting at 'src' and writes them to 'buffer'. 'buffer_size'
; bytes are read and copied. Catches bus errors and returns -1 in such an event.
; Returns 0 if all bytes have been successfully read. Must be called from
; supervisor mode.
_cpu_guarded_read:
    inline
    cargs   mgr_src.l, mgr_buffer.l, mgr_buffer_size.l

        move.l  mgr_src(sp), a0
        move.l  mgr_buffer(sp), a1
        move.l  mgr_buffer_size(sp), d0
        movem.l a2 - a3, -(sp)

        ; compute the address of the bus error vector and park it in a3
        movec   vbr, a3
        addq.l  #8, a3

        ; install our special bus error handler
        move.l  (a3), -(sp)
        lea     .mem_bus_error_handler(pc), a2
        move.l  a2, (a3)

        ; Read the bytes
        tst.l   d0
        beq.s   .success   ; nothing to do if buffer_size == 0
.L1:
        move.b  (a0)+, (a1)+
        subq.l  #1, d0
        bne.s   .L1

.success:
        moveq   #0, d0
.done:
        move.l  (sp)+, (a3)
        movem.l (sp)+, a2 - a3
        rts

.mem_bus_error_handler:
        ; pop the exception stack frame off the stack
        jsr     _pop_exception_stack_frame(pc)
        moveq   #-1, d0
        bra.s   .done
    einline


;-------------------------------------------------------------------------------
; int cpu_guarded_write(void* dst, const void* buffer, size_t buffer_size)
; Writes the bytes starting at 'buffer' to 'dst'. 'buffer_size' bytes are written.
; Catches bus errors and returns -1 in such an event. Returns 0 if all bytes have
; been successfully written. Must be called from supervisor mode.
_cpu_guarded_write:
    inline
    cargs   mgw_dst.l, mgw_buffer.l, mgw_buffer_size.l

        move.l  mgw_dst(sp), a0
        move.l  mgw_buffer(sp), a1
        move.l  mgw_buffer_size(sp), d0
        movem.l a2 - a3, -(sp)

        ; compute the address of the bus error vector and park it in a3
        movec   vbr, a3
        addq.l  #8, a3

        ; install our special bus error handler
        move.l  (a3), -(sp)
        lea     .mem_bus_error_handler(pc), a2
        move.l  a2, (a3)

        ; Write the bytes
        tst.l   d0
        beq.s   .success   ; nothing to do if buffer_size == 0
.L1:
        move.b  (a1)+, (a0)+
        subq.l  #1, d0
        bne.s   .L1

.success:
        moveq   #0, d0
.done:
        move.l  (sp)+, (a3)
        movem.l (sp)+, a2 - a3
        rts

.mem_bus_error_handler:
        ; pop the exception stack frame off the stack
        jsr     _pop_exception_stack_frame(pc)
        moveq   #-1, d0
        bra.s   .done
    einline


;-------------------------------------------------------------------------------
; unsigned int cpu68k_as_read_byte(void* p, int addr_space)
; Reads a byte from address 'p' in the address space 'addr_space'.
_cpu68k_as_read_byte:
    inline
    cargs   arb_p.l, arb_addr_space.l

        DISABLE_INTERRUPTS d1
        move.l  arb_p(sp), a0
        move.l  arb_addr_space(sp), d0
        movec   d0, sfc
        moveq   #0, d0
        moves.b (a0), d0
        RESTORE_INTERRUPTS d1
        rts
    einline


;-------------------------------------------------------------------------------
; void cpu68k_as_write_byte(void* p, int addr_space, unsigned int val)
; Writes the byte 'val' to address 'p' in the address space 'addr_space'.
_cpu68k_as_write_byte:
    inline
    cargs   awb_p.l, awb_addr_space.l, awb_val.l

        DISABLE_INTERRUPTS d1
        move.l  awb_p(sp), a0
        move.l  awb_addr_space(sp), d0
        movec   d0, dfc
        move.l  awb_val(sp), d0
        moves.b d0, (a0)
        RESTORE_INTERRUPTS d1
        rts
    einline


;-------------------------------------------------------------------------------
; void cpu_sleep(void)
; Moves the CPU to (a low power) sleep state until an interrupt occurs.
; NOTE: Amiga 3000/4000 motherboards are not compatible with the 68060 lpstop
; instruction since this instruction expects that the bus is driven in a
; particular way and the Amiga hardware doesn't know anything about that.
_cpu_sleep:
    inline
        stop    #$2000
        rts
    einline


;-------------------------------------------------------------------------------
; void cpu_halt(void)
; Turns interrupt recognition off and halts the CPU in an endless loop.
_cpu_halt:
    inline
        stop    #$2700
        bra.s   _cpu_halt
    einline


;-------------------------------------------------------------------------------
; void cpu_enable_instruction_cache(int cpu_family)
; Enables the instruction cache. The MMU and the transparent translation registers
; are off. This means that instructions are cached no matter where they are located
; in memory. The data cache stays off.
_cpu_enable_instruction_cache:
    inline
    cargs ceic_cpu_family.l
        move.l  ceic_cpu_family(sp), d0
        cmp.l   #CPU_FAMILY_68040, d0
        bge.s   .enable_040_060

        movec   cacr, d0
        bset    #CACR020_CI_BIT, d0
        bset    #CACR020_EI_BIT, d0
        movec   d0, cacr        ; clear and enable the cache
        rts

.enable_040_060:
        ; a reset doesn't invalidate the cache entries
        nop
        cinva   bc
        movec   cacr, d0
        bset    #CACR_EIC_BIT, d0
        movec   d0, cacr
        rts
    einline


;-------------------------------------------------------------------------------
; void cpu_flush_instruction_cache(int cpu_family)
; Removes all entries from the instruction cache and the branch cache. This must
; be called after new code was written to memory and before it is executed.
_cpu_flush_instruction_cache:
    inline
    cargs cfic_cpu_family.l
        move.l  cfic_cpu_family(sp), d1
        cmp.l   #CPU_FAMILY_68040, d1
        bge.s   .flush_040_060

        movec   cacr, d0
        bset    #CACR020_CI_BIT, d0
        movec   d0, cacr
        rts

.flush_040_060:
        nop
        cpusha  bc              ; writes modified data back to memory first if the data cache is on
        cmp.l   #CPU_FAMILY_68060, d1
        bne.s   .done
        movec   cacr, d0
        bset    #CACR_CABC_BIT, d0
        movec   d0, cacr
.done:
        rts
    einline


;-------------------------------------------------------------------------------
; void cpu_enable_branch_cache(int flag)
; Enables/disables the branch cache on the 68060.
; NOTE: assumes IRQs are off on call
_cpu_enable_branch_cache:
    inline
    cargs cebc_flag.l
        move.l  cebc_flag(sp), d0
        beq.s   .disable_branch_cache
        movec   cacr, d0
        bset    #CACR_CABC_BIT, d0
        movec   d0, cacr        ; clear all cache entries
        movec   cacr, d0
        bset    #CACR_EBC_BIT, d0
        movec   d0, cacr        ; enable branch cache
        rts

.disable_branch_cache:
        movec   cacr, d0
        bclr    #CACR_EBC_BIT, d0
        movec   d0, cacr
        rts
    einline


;-------------------------------------------------------------------------------
; void cpu_clear_branch_cache(void)
; Clears all branch cache entries.
_cpu_clear_branch_cache:
    inline
        move.l  d0, -(sp)
        movec   cacr, d0
        bset    #CACR_CABC_BIT, d0
        movec   d0, cacr        ; clear all cache entries
        move.l  (sp)+, d0
        rts
    einline


;-------------------------------------------------------------------------------
; void cpu060_set_pcr_bits(uint32_t bits)
; Sets bits in the 68060 PCR.
_cpu060_set_pcr_bits:
    inline
    cargs cspb_bits.l
        move.l  cspb_bits(sp), d0
        movec   pcr, d1
        or.l    d0, d1
        movec   d1, pcr
        rts
    einline


;-------------------------------------------------------------------------------
; uintptr_t usp_get(void)
; Returns the current user stack pointer.
_usp_get:
        movec.l usp, a0
        move.l  a0, d0
        rts


;-------------------------------------------------------------------------------
; void usp_set(uintptr_t sp)
; Updates the current user stack pointer to 'sp'.
_usp_set:
    inline
    cargs usps_pc.l
        move.l  usps_pc(sp), a0
        movec.l a0, usp     ; 68060 errata, I11
        rts
    einline


;-------------------------------------------------------------------------------
; uintptr_t usp_grow(size_t nbytes)
; Grows the current user stack by 'pushing' 'nbytes' on it. Returns the new sp.
_usp_grow:
    inline
    cargs usp_gr_nbytes.l
        move.l  usp_gr_nbytes(sp), d0
        movec.l usp, a0
        sub.l   d0, a0
        movec.l a0, usp     ; 68060 errata, I11
        move.l  a0, d0
        rts
    einline


;-------------------------------------------------------------------------------
; void usp_shrink(size_t nbytes)
; Shrinks the current user stack by 'popping off' 'nbytes'.
_usp_shrink:
    inline
    cargs usp_sh_nbytes.l
        move.l  usp_sh_nbytes(sp), d0
        movec.l usp, a0
        add.l   d0, a0
        movec.l a0, usp     ; 68060 errata, I11
        rts
    einline
