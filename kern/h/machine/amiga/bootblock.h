// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#ifndef _MACHINE_AMIGA_BOOTBLOCK_H
#define _MACHINE_AMIGA_BOOTBLOCK_H 1

#include <stdint.h>

// Size of an Amiga boot block in bytes. It is stored at the very beginning of
// the disk
#define AMI_BOOTBLOCK_SIZE          1024

// 'DOS\0'
#define AMI_BOOTBLOCK_SIGNATURE     0x444f5300

// 'SeBt'
#define AMI_BOOTRECORD_SIGNATURE    0x53654274
#define AMI_BOOTRECORD_VERSION      1


// Tells the boot block where the kernel is stored
// Note: Keep in sync with kern/bootblock/bootblock.s
typedef struct ami_bootrecord {
    uint32_t    signature;      // AMI_BOOTRECORD_SIGNATURE
    uint32_t    version;        // AMI_BOOTRECORD_VERSION
    uint32_t    kernelOffset;   // Offset in bytes from the start of the device to the kernel file
    uint32_t    kernelSize;     // Size of the kernel file in bytes. 0 if there is no kernel
} ami_bootrecord_t;

// An Amiga boot block. All fields are stored in big endian order. The 32bit sum
// of all long words in the boot block, with the carry added back in, is
// 0xffffffff if the checksum is correct.
typedef struct ami_bootblock {
    uint32_t            signature;      // AMI_BOOTBLOCK_SIGNATURE
    uint32_t            checksum;
    uint32_t            rootBlock;      // Not used by Serena
    uint32_t            entry;          // Kickstart calls this address
    ami_bootrecord_t    bootRecord;
    uint8_t             code[AMI_BOOTBLOCK_SIZE - 32];
} ami_bootblock_t;

#endif /* _MACHINE_AMIGA_BOOTBLOCK_H */
