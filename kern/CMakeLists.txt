# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# The Serena kernel
#
# Every directory in src/ is a package. The packages are linked in the order
# in which they are declared below. The HAL packages must come first because
# they contain the reset/boot code that has to be at the start of the kernel
# image.
#

serena_add_kernel(kernel
    OUTPUT_FILE "${SERENA_PRODUCT_DIR}/kernel.bin"
    LINKER_SCRIPT "${SERENA_ROOT_DIR}/tools/etc/m68k-amiga-kern.ld"
    MAP_FILE "${SERENA_PRODUCT_DIR}/kernel_mappings.txt"
    INCLUDES h src "${SERENA_USER_LIB_DIR}/libc/h"
    LINK libsc
)

serena_add_package(kernel DIR src/hal/hw/m68k)
serena_add_package(kernel DIR src/hal/hw/m68k-amiga)
serena_add_package(kernel DIR src/boot)
serena_add_package(kernel DIR src/console)
serena_add_package(kernel DIR src/diskcache)
serena_add_package(kernel DIR src/kdispatch)
serena_add_package(kernel DIR src/driver)
serena_add_package(kernel DIR src/driver/disk)
serena_add_package(kernel DIR src/driver/hid)
serena_add_package(kernel DIR src/driver/hw/m68k-amiga)
serena_add_package(kernel DIR src/driver/hw/m68k-amiga/floppy)
serena_add_package(kernel DIR src/driver/hw/m68k-amiga/graphics)
serena_add_package(kernel DIR src/driver/hw/m68k-amiga/hid)
serena_add_package(kernel DIR src/driver/hw/m68k-amiga/zorro)
serena_add_package(kernel DIR src/evm)
serena_add_package(kernel DIR src/filemanager)
serena_add_package(kernel DIR src/filesystem)
serena_add_package(kernel DIR src/filesystem/kernfs)
serena_add_package(kernel DIR src/filesystem/serenafs)
serena_add_package(kernel DIR src/handler)
serena_add_package(kernel DIR src/ipc)
serena_add_package(kernel DIR src/kei)
serena_add_package(kernel DIR src/kernlib)
serena_add_package(kernel DIR src/kobj)
serena_add_package(kernel DIR src/process)
serena_add_package(kernel DIR src/sched)
serena_add_package(kernel DIR src/security)
serena_add_package(kernel DIR src/syscall)
serena_add_package(kernel DIR src/terminal)
serena_add_package(kernel DIR src/vm)
