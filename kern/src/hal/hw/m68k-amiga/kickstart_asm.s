; SPDX-License-Identifier: MIT
;
; Copyright (c) 2027 Dietmar Planitzer
;

;
; The entry point of the kernel that is loaded from disk. Takes the machine over
; from Kickstart. See kern/docs/BootPlan.md
;

    ifnd BOOT_FROM_ROM

    include "chipset.i"
    include <hal/hw/m68k/cpu.i>
    include <hal/hw/m68k/lowmem.i>

    xref _Reset

    xdef _kickstart_entry
    xdef _g_ks_info


; Keep in sync with kickstart.h
KS_MEM_CAPACITY         equ     16
KS_BOARD_CAPACITY       equ     16
KS_RAM_GRANULARITY      equ     $40000

SLOW_RAM_LOW            equ     $00c00000
SLOW_RAM_HIGH           equ     $00dc0000
MOTHERBOARD_RAM_LOW     equ     $07000000
MOTHERBOARD_RAM_HIGH    equ     $08000000

    clrso
ksm_attributes          so.l    1       ; 4
ksm_lower               so.l    1       ; 4
ksm_upper               so.l    1       ; 4
ksm_SIZEOF              so

    clrso
ksb_flags               so.l    1       ; 4
ksb_rom                 so.b    16      ; 16
ksb_addr                so.l    1       ; 4
ksb_size                so.l    1       ; 4
ksb_SIZEOF              so

    clrso
ksi_mem_count           so.l    1
ksi_mem                 so.b    KS_MEM_CAPACITY*ksm_SIZEOF
ksi_board_count         so.l    1
ksi_board               so.b    KS_BOARD_CAPACITY*ksb_SIZEOF
ksi_SIZEOF              so


; The RAM region that receives the kernel must have at least this much free memory
; left for the boot allocator
KERNEL_HEADROOM         equ     $10000


; exec.library
EXEC_MEM_LIST           equ     322
LVO_SUPERVISOR          equ     -30
LVO_OPEN_LIBRARY        equ     -552

; struct MemHeader
MH_SUCC                 equ     0       ; long
MH_ATTRIBUTES           equ     14      ; word
MH_LOWER                equ     20      ; long
MH_UPPER                equ     24      ; long
MEMB_CHIP               equ     1


; expansion.library
LVO_FIND_CONFIG_DEV     equ     -72

; struct ConfigDev
CD_FLAGS                equ     14      ; byte
CD_ROM                  equ     16      ; 16 bytes
CD_BOARD_ADDR           equ     32      ; long
CD_BOARD_SIZE           equ     36      ; long


; GemDOS file header
GD_TEXT_SIZE            equ     2       ; long
GD_DATA_SIZE            equ     6       ; long
GD_BSS_SIZE             equ     10      ; long
GD_SYMBOLS_SIZE         equ     14      ; long
GD_ABS_FLAG             equ     26      ; word. != 0 -> no relocation information
GD_SIZEOF               equ     28


;-------------------------------------------------------------------------------
; Called by the boot block, which has loaded the kernel file into memory. This is
; the very first byte of the text segment. On entry:
; a0: start of the kernel file in memory
; a1: I/O request (not used)
; a6: ExecBase
;
; The kernel isn't relocated yet. So this code has to be position-independent. An
; absolute reference to a symbol is the offset of the symbol from the start of the
; text segment, until the kernel has been relocated.
;
; Register usage:
; d2: size of the kernel in memory: text, data and bss
; d3: size of text and data
; d4: final address of the kernel
; a2: start of the kernel file
; a3: start of the text segment in the kernel file
; a4: g_ks_info in the kernel file
    align 2
_kickstart_entry:
    inline
        move.l  a0, a2
        lea     GD_SIZEOF(a2), a3
        move.l  #_g_ks_info, d0
        lea     (a3, d0.l), a4


        ; get the memory regions
        move.l  EXEC_MEM_LIST(a6), a0
        lea     ksi_mem(a4), a1
        moveq   #0, d0
.mem_loop:
        move.l  MH_SUCC(a0), d1             ; 0 -> end of the list
        beq.s   .mem_done
        cmp.w   #KS_MEM_CAPACITY, d0
        bhs.s   .mem_done
        moveq   #0, d2
        move.w  MH_ATTRIBUTES(a0), d2
        move.l  d2, (a1)+
        move.l  MH_LOWER(a0), (a1)+
        move.l  MH_UPPER(a0), (a1)+
        addq.w  #1, d0
        move.l  d1, a0
        bra.s   .mem_loop
.mem_done:
        move.l  d0, ksi_mem_count(a4)


        ; get the expansion boards
        lea     expansion_name(pc), a1
        moveq   #0, d0
        jsr     LVO_OPEN_LIBRARY(a6)
        tst.l   d0
        beq.s   .no_expansion

        move.l  a6, -(sp)
        move.l  d0, a6
        lea     ksi_board(a4), a5
        moveq   #0, d3
        sub.l   a0, a0                      ; start at the first board
.board_loop:
        cmp.w   #KS_BOARD_CAPACITY, d3
        bhs.s   .board_done
        moveq   #-1, d0                     ; any manufacturer
        moveq   #-1, d1                     ; any product
        jsr     LVO_FIND_CONFIG_DEV(a6)
        tst.l   d0
        beq.s   .board_done
        move.l  d0, a0                      ; the next search starts behind this board
        moveq   #0, d1
        move.b  CD_FLAGS(a0), d1
        move.l  d1, (a5)+
        move.l  CD_ROM(a0), (a5)+
        move.l  CD_ROM+4(a0), (a5)+
        move.l  CD_ROM+8(a0), (a5)+
        move.l  CD_ROM+12(a0), (a5)+
        move.l  CD_BOARD_ADDR(a0), (a5)+
        move.l  CD_BOARD_SIZE(a0), (a5)+
        addq.w  #1, d3
        bra.s   .board_loop
.board_done:
        move.l  d3, ksi_board_count(a4)
        move.l  (sp)+, a6
.no_expansion:


        ; find the RAM region for the kernel. The best one is the motherboard RAM
        ; with the highest address. RAM that isn't on the motherboard is ignored
        ; d5: number of regions left, d6: upper bound, d7: rank of the region
        ; a1: rank of the best region, d4: upper bound of the best region
        move.l  GD_TEXT_SIZE(a2), d3
        add.l   GD_DATA_SIZE(a2), d3
        move.l  d3, d2
        add.l   GD_BSS_SIZE(a2), d2

        moveq   #0, d4
        sub.l   a1, a1
        lea     ksi_mem(a4), a0
        move.l  ksi_mem_count(a4), d5
        bra.s   .region_next
.region_loop:
        move.l  (a0)+, d0                   ; attributes
        move.l  (a0)+, d1                   ; lower
        move.l  (a0)+, d6                   ; upper
        and.l   #~(KS_RAM_GRANULARITY-1), d1
        add.l   #KS_RAM_GRANULARITY-1, d6
        and.l   #~(KS_RAM_GRANULARITY-1), d6

        moveq   #1, d7
        btst    #MEMB_CHIP, d0
        bne.s   .region_check
        moveq   #2, d7
        cmp.l   #SLOW_RAM_LOW, d1
        blo.s   .region_next
        cmp.l   #SLOW_RAM_HIGH, d1
        blo.s   .region_check
        moveq   #3, d7
        cmp.l   #MOTHERBOARD_RAM_LOW, d1
        blo.s   .region_next
        cmp.l   #MOTHERBOARD_RAM_HIGH, d1
        bhs.s   .region_next

.region_check:
        ; is it big enough?
        move.l  d6, d0
        sub.l   d1, d0
        sub.l   #KERNEL_HEADROOM, d0
        bcs.s   .region_next
        cmp.l   d2, d0
        blo.s   .region_next

        ; is it better?
        cmp.l   a1, d7
        blo.s   .region_next
        bhi.s   .region_take
        cmp.l   d4, d6
        bls.s   .region_next
.region_take:
        move.l  d7, a1
        move.l  d6, d4
.region_next:
        dbra    d5, .region_loop            ; ends right away if the count is 0

        tst.l   d4
        beq     .failed


        ; the kernel goes to the end of the region, aligned to a page
        sub.l   d2, d4
        and.l   #~4095, d4


        ; The kernel file and the final location of the kernel may overlap. This is
        ; fine as long as the copy loop doesn't overwrite this code
        lea     kickstart_entry_end(pc), a0
        cmp.l   a0, d4
        bhs.s   .location_ok
        move.l  d4, d0
        add.l   d2, d0
        cmp.l   a2, d0
        bhi     .failed
.location_ok:


        ; Kickstart isn't needed anymore. Take over the machine
        lea     .supervisor(pc), a5
        jmp     LVO_SUPERVISOR(a6)          ; never returns


.supervisor:
        ; interrupts off, wait for the blitter, DMA off
        move.w  #$2700, sr
        lea     CUSTOM_BASE, a0
        move.w  #$7fff, INTENA(a0)
        tst.w   DMACONR(a0)                 ; old Agnus: the first read may be wrong
.wait_blitter:
        btst    #14-8, DMACONR(a0)
        bne.s   .wait_blitter
        move.w  #$7fff, DMACON(a0)


        ; Not every CPU has all of the registers below. An instruction that the
        ; CPU doesn't know continues at the address in a5
        movec   vbr, a0
        lea     .unknown_instruction(pc), a1
        move.l  a1, 4*4(a0)                 ; illegal instruction
        move.l  a1, 11*4(a0)                ; line F
        move.l  sp, a6


        ; Is this a 68040/68060 or a 68020/68030? Only the former have the bits
        ; EDC and EIC in the CACR. They always read as 0 on the other CPUs. Do not
        ; change the CACR of a 68040/68060 as long as its data cache is on
        movec   cacr, d0
        and.l   #(1<<CACR_EDC_BIT)|(1<<CACR_EIC_BIT), d0
        bne.s   .is_040_060
        move.l  #1<<CACR_EIC_BIT, d0
        movec   d0, cacr
        movec   cacr, d0
        btst    #CACR_EIC_BIT, d0
        bne.s   .is_040_060


        ; 68020, 68030: clear the caches and turn them off. The data cache is a
        ; write-through cache. Then turn the MMU off, if there is one
        move.l  #$0808, d0
        movec   d0, cacr

        lea     .030_tt(pc), a5
        clr.l   -(sp)
        dc.w    $f017, $4000                ; pmove.l (sp), tc
.030_tt:
        lea     .mmu_is_off(pc), a5
        clr.l   -(sp)
        dc.w    $f017, $0800                ; pmove.l (sp), tt0
        dc.w    $f017, $0c00                ; pmove.l (sp), tt1
        bra.s   .mmu_is_off


        ; 68040, 68060: write the data cache back to memory and turn the caches
        ; off. Then turn the MMU off
.is_040_060:
        nop
        cpusha  bc
        nop
        moveq   #0, d0
        movec   d0, cacr
        nop

        lea     .040_tt(pc), a5
        movec   d0, tc
.040_tt:
        lea     .mmu_is_off(pc), a5
        movec   d0, itt0
        movec   d0, itt1
        movec   d0, dtt0
        movec   d0, dtt1
        pflusha
        nop
        bra.s   .mmu_is_off


.unknown_instruction:
        move.l  a6, sp
        jmp     (a5)


.mmu_is_off:
        ; get the addresses that we need later. They change once the kernel has
        ; been relocated
        move.l  #_cpu_vector_table, d5
        add.l   d4, d5
        move.l  #_Reset, d6
        add.l   d4, d6


        ; relocate the kernel for its final address
        tst.w   GD_ABS_FLAG(a2)
        bne.s   .reloc_done
        lea     (a3, d3.l), a0
        add.l   GD_SYMBOLS_SIZE(a2), a0     ; a0 := relocation information
        move.l  (a0)+, d0                   ; offset of the first long word
        beq.s   .reloc_done
        lea     (a3, d0.l), a1
.reloc_loop:
        add.l   d4, (a1)
.reloc_next:
        moveq   #0, d0
        move.b  (a0)+, d0
        beq.s   .reloc_done                 ; 0 -> end
        cmp.b   #1, d0
        beq.s   .reloc_skip                 ; 1 -> skip 254 bytes
        add.l   d0, a1
        bra.s   .reloc_loop
.reloc_skip:
        lea     254(a1), a1
        bra.s   .reloc_next
.reloc_done:


        ; move text and data to the final address. This may overwrite the stack
        ; and everything else that belongs to Kickstart. Start at the end since the
        ; source and the destination may overlap
        addq.l  #3, d3
        and.l   #~3, d3
        lea     (a3, d3.l), a0
        move.l  d4, a1
        add.l   d3, a1
        lsr.l   #2, d3
.copy_loop:
        move.l  -(a0), -(a1)
        subq.l  #1, d3
        bne.s   .copy_loop


        ; do what the CPU does after a reset: set up the vector table and the stack
        movec   d5, vbr
        lea     RESET_STACK_BASE, sp


        ; clear the area where the ROM kernel stores its vector table. So that it
        ; has a defined content
        sub.l   a0, a0
        move.w  #(CPU_VECTORS_SIZEOF/4)-1, d0
.clear_loop:
        clr.l   (a0)+
        dbra    d0, .clear_loop

        move.l  d6, a0
        jmp     (a0)                        ; _Reset


        ; not enough memory
.failed:
        lea     CUSTOM_BASE, a0
        move.w  #$7fff, INTENA(a0)
        move.w  #$7fff, DMACON(a0)
        move.w  #$0c00, BPLCON3(a0)         ; AGA: color bank 0
        move.w  #RGB_GREEN, COLOR00(a0)
.halt:
        bra.s   .halt
    einline

expansion_name:
    dc.b    "expansion.library", 0
    align 2
kickstart_entry_end:


    section "DATA", data
    align 2
; ks_info_t g_ks_info
; In the data segment because the bss isn't part of the kernel file
_g_ks_info:
    dcb.b   ksi_SIZEOF, 0

    endif ; BOOT_FROM_ROM
