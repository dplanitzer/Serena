# SPDX-License-Identifier: MIT
#
# Copyright (c) 2027 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# bootblock: the boot block that loads the kernel from disk
#
# A raw binary of at most 1024 bytes. 'diskimage format --boot-block' installs
# it on a disk.
#

set(SERENA_BOOT_BLOCK_FILE "${SERENA_PRODUCT_DIR}/bootblock.bin")
set_property(GLOBAL PROPERTY SERENA_BOOT_BLOCK_FILE "${SERENA_BOOT_BLOCK_FILE}")

add_custom_command(
    OUTPUT "${SERENA_BOOT_BLOCK_FILE}"
    COMMAND "${CMAKE_VASM_COMPILER}" -Fbin -quiet -nosym -spaces -m68000
        "-I${SERENA_KERNEL_DIR}/src"
        -o "${SERENA_BOOT_BLOCK_FILE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/bootblock.s"
    DEPENDS
        bootblock.s
        "${SERENA_KERNEL_DIR}/src/hal/hw/m68k-amiga/chipset.i"
    COMMENT "Making boot block"
    VERBATIM
)
add_custom_target(bootblock ALL DEPENDS "${SERENA_BOOT_BLOCK_FILE}")

add_custom_target(clean-bootblock
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${SERENA_BOOT_BLOCK_FILE}"
    VERBATIM
)
