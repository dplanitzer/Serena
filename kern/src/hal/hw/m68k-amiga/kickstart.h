// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#ifndef _KICKSTART_H
#define _KICKSTART_H

#include <stdint.h>
#include <stddef.h>

#ifndef BOOT_FROM_ROM

// Max number of memory regions and expansion boards that we take from Kickstart
#define KICKSTART_MEM_CAPACITY      16
#define KICKSTART_BOARD_CAPACITY    16


// ks_mem_t.attributes
#define KICKSTART_MEMF_CHIP     0x0002

// An entry of Exec's memory list. Note that the lower and upper bounds are not
// the real limits of the RAM. Exec excludes some memory that it uses for itself.
typedef struct ks_mem {
    uint32_t        attributes;
    char* _Nullable lower;
    char* _Nullable upper;
} ks_mem_t;


// ks_board_t.flags
#define KICKSTART_BOARDF_SHUTUP     0x01    /* The board was shut up */
#define KICKSTART_BOARDF_BADMEMORY  0x04    /* The RAM on the board is defective */

// An expansion board that Kickstart has configured
typedef struct ks_board {
    uint32_t            flags;
    uint8_t             rom[16];    // Autoconfig data: type, product, flags, reserved, manufacturer (2 bytes), serial number (4 bytes), ... Not inverted
    uint8_t* _Nullable  addr;
    size_t              size;
} ks_board_t;


// The information that we get from Kickstart. It is collected by the kernel entry
// code in kickstart_asm.s, before it shuts Kickstart down.
// Note: Keep in sync with kickstart_asm.s
typedef struct ks_info {
    size_t      mem_count;
    ks_mem_t    mem[KICKSTART_MEM_CAPACITY];
    size_t      board_count;
    ks_board_t  board[KICKSTART_BOARD_CAPACITY];
} ks_info_t;

extern const ks_info_t g_ks_info;


// Kickstart's memory regions are rounded outwards to this granularity to get the
// real limits of the chip and motherboard RAM
// Note: Keep in sync with kickstart_asm.s
#define KICKSTART_RAM_GRANULARITY   0x40000

// Address ranges of the motherboard RAM
// Note: Keep in sync with kickstart_asm.s
#define SLOW_RAM_LOW                ((char*)0x00c00000)
#define SLOW_RAM_HIGH               ((char*)0x00dc0000)
#define MOTHERBOARD_RAM_LOW         ((char*)0x07000000)
#define MOTHERBOARD_RAM_HIGH        ((char*)0x08000000)

#endif /* BOOT_FROM_ROM */
#endif /* _KICKSTART_H */
