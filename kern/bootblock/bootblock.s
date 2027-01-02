; SPDX-License-Identifier: MIT
;
; Copyright (c) 2027 Dietmar Planitzer
;

;
; The boot block of an Amiga disk. Kickstart loads it into memory and calls the
; code at offset 12. It loads the kernel file into chip RAM and jumps to the
; kernel.
;
; The code is position-independent and only uses MC68000 instructions, so that it
; is able to show an error on a machine with a 68000. The diskimage tool installs
; the boot block: it calculates the checksum and fills in the boot record.
;
; The screen shows one of these colors if the kernel can not be started:
; yellow    the CPU is not supported. At least a 68020 is required
; green     not enough chip RAM
; red       the kernel could not be read from the disk
; blue      there is no kernel on the disk
;

    include <hal/hw/m68k-amiga/chipset.i>


BOOTBLOCK_SIZEOF    equ     1024

; Colors
RGB_RED             equ     $0f00
RGB_GREEN           equ     $00f0
RGB_BLUE            equ     $000f
RGB_YELLOW          equ     $0ff0


; exec.library
LIB_VERSION         equ     20          ; word
EXEC_ATTN_FLAGS     equ     296         ; word
AFB_68020           equ     1           ; also set if the CPU is a 68030 or better

LVO_ALLOC_MEM       equ     -198
LVO_DO_IO           equ     -456
LVO_CACHE_CLEAR_U   equ     -636        ; V37+

MEMF_PUBLIC         equ     1
MEMF_CHIP           equ     2


; I/O request
IO_COMMAND          equ     28          ; word
IO_LENGTH           equ     36          ; long
IO_DATA             equ     40          ; long
IO_OFFSET           equ     44          ; long

CMD_READ            equ     2
TD_MOTOR            equ     9


; The kernel is a GemDOS executable. The text segment follows the file header
GEMDOS_MAGIC        equ     $601a
GEMDOS_HEADER_SIZEOF equ    28


; The boot record (keep in sync with machine/amiga/bootblock.h)
    clrso
br_signature        so.l    1           ; 4
br_version          so.l    1           ; 4
br_kernel_offset    so.l    1           ; 4
br_kernel_size      so.l    1           ; 4
br_SIZEOF           so


;-------------------------------------------------------------------------------
; Boot block header
bootblock:
    dc.b    "DOS", 0                    ; 0,  signature
    dc.l    0                           ; 4,  checksum
    dc.l    0                           ; 8,  root block
    bra.w   boot                        ; 12, entry point

bootrecord:
    dc.b    "SeBt"                      ; 16, signature
    dc.l    1                           ; 20, version
    dc.l    0                           ; 24, offset of the kernel file from the start of the device
    dc.l    0                           ; 28, size of the kernel file in bytes


;-------------------------------------------------------------------------------
; Called by Kickstart. Never returns. On entry:
; a1: I/O request that was used to read the boot block
; a6: ExecBase
;
; Calls the kernel entry point (the first byte of the text segment) with:
; a0: start of the kernel file in memory
; a1: I/O request
; a6: ExecBase
;
; Register usage:
; d6: size of the kernel file, rounded up to full blocks
; d7: screen color if the next step fails
; a3: boot record
; a4: start of the kernel file in memory
; a5: I/O request
boot:
    move.l  a1, a5
    lea     bootrecord(pc), a3

    ; need at least a 68020
    move.w  #RGB_YELLOW, d7
    btst    #AFB_68020, EXEC_ATTN_FLAGS+1(a6)
    beq.s   boot_failed

    ; is there a kernel?
    move.w  #RGB_BLUE, d7
    move.l  br_kernel_size(a3), d6
    beq.s   boot_failed

    ; allocate memory for the kernel file. This has to be chip RAM because old
    ; trackdisk.device versions are not able to read into fast RAM
    move.w  #RGB_GREEN, d7
    add.l   #511, d6
    and.l   #$fffffe00, d6
    move.l  d6, d0
    moveq   #MEMF_PUBLIC|MEMF_CHIP, d1
    jsr     LVO_ALLOC_MEM(a6)
    move.l  d0, a4
    tst.l   d0
    beq.s   boot_failed

    ; load the kernel file
    move.w  #RGB_RED, d7
    move.l  a5, a1
    move.w  #CMD_READ, IO_COMMAND(a1)
    move.l  d6, IO_LENGTH(a1)
    move.l  a4, IO_DATA(a1)
    move.l  br_kernel_offset(a3), IO_OFFSET(a1)
    jsr     LVO_DO_IO(a6)
    tst.b   d0
    bne.s   boot_failed

    ; is this really a kernel?
    move.w  #RGB_BLUE, d7
    cmp.w   #GEMDOS_MAGIC, (a4)
    bne.s   boot_failed

    ; make sure that the CPU sees the code that we've just loaded. Kickstart
    ; versions before 2.04 do not have this function
    cmp.w   #37, LIB_VERSION(a6)
    blo.s   .1
    jsr     LVO_CACHE_CLEAR_U(a6)
.1:

    ; start the kernel
    move.l  a4, a0
    move.l  a5, a1
    jmp     GEMDOS_HEADER_SIZEOF(a4)


;-------------------------------------------------------------------------------
; Turns the drive motor off, shows the color in d7 and stops
boot_failed:
    move.l  a5, a1
    move.w  #TD_MOTOR, IO_COMMAND(a1)
    clr.l   IO_LENGTH(a1)
    jsr     LVO_DO_IO(a6)

    ; interrupts and DMA off. Otherwise Kickstart's Copper program would set its
    ; own background color
    lea     CUSTOM_BASE, a0
    move.w  #$7fff, INTENA(a0)
    move.w  #$7fff, DMACON(a0)
    move.w  #$0c00, BPLCON3(a0)         ; AGA: color bank 0
    move.w  d7, COLOR00(a0)
.1:
    bra.s   .1


    ifgt (* - bootblock) - BOOTBLOCK_SIZEOF
        fail "the boot block is too big."
    endif
