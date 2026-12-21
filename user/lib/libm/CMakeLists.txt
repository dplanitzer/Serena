# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# libm: the C math library (based on openlibm)
#

serena_add_library(libm
    PUBLIC_INCLUDES h
    PRIVATE_INCLUDES src/core
    DEFINES __LIBM_BUILD__=1 OPENLIBM_ONLY_THREAD_SAFE=1
    C_OPTIONS -dontwarn=51
    LINK libc
)

serena_add_package(libm DIR src/arch/m68k)
serena_add_package(libm DIR src/bsdext)
serena_add_package(libm DIR src/complex)
serena_add_package(libm DIR src/core)
serena_add_package(libm DIR src/ld128)
serena_add_package(libm DIR src/ld80)
serena_add_package(libm DIR src/vbcc)
