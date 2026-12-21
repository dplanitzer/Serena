# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# The parts of the vbcc tool chain setup that the Serena OS build and the SDK
# have in common. Included by their toolchain files, which have to set
# SERENA_LIBTOOL first.
#

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR m68k)

if(NOT "${CMAKE_CURRENT_LIST_DIR}" IN_LIST CMAKE_MODULE_PATH)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")
endif()


# --------------------------------------------------------------------------
# vbcc
#

if(NOT DEFINED ENV{VBCC})
    message(FATAL_ERROR "The environment variable 'VBCC' must point to the vbcc tool chain directory.")
endif()

file(TO_CMAKE_PATH "$ENV{VBCC}" SERENA_VBCC_DIR)
set(SERENA_VBCC_BIN_DIR "${SERENA_VBCC_DIR}/bin")

find_program(SERENA_VC vc HINTS "${SERENA_VBCC_BIN_DIR}" NO_DEFAULT_PATH)
find_program(SERENA_VASM vasmm68k_mot HINTS "${SERENA_VBCC_BIN_DIR}" NO_DEFAULT_PATH)
find_program(SERENA_VLINK vlink HINTS "${SERENA_VBCC_BIN_DIR}" NO_DEFAULT_PATH)

if(NOT SERENA_VC OR NOT SERENA_VASM OR NOT SERENA_VLINK)
    message(FATAL_ERROR "vc, vasmm68k_mot and vlink must exist in '${SERENA_VBCC_BIN_DIR}'.")
endif()

# vc runs the compiler and the assembler by name. They must be on the PATH.
find_program(SERENA_VBCCM68K vbccm68k)
if(NOT SERENA_VBCCM68K)
    message(FATAL_ERROR "vbccm68k was not found on the PATH. Add '${SERENA_VBCC_BIN_DIR}' to the PATH environment variable.")
endif()


# --------------------------------------------------------------------------
# Compilers
#
# vc can not build a host program, so skip CMake's compiler checks. The
# command lines are defined in VbccRules.cmake.
#

set(CMAKE_C_COMPILER "${SERENA_VC}")
set(CMAKE_C_COMPILER_ID VBCC)
set(CMAKE_C_COMPILER_ID_RUN TRUE)
set(CMAKE_C_COMPILER_FORCED TRUE)

set(CMAKE_VASM_COMPILER "${SERENA_VASM}")

set(CMAKE_AR "${SERENA_LIBTOOL}" CACHE FILEPATH "Archiver" FORCE)
set(CMAKE_LINKER "${SERENA_VLINK}" CACHE FILEPATH "Linker" FORCE)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_USER_MAKE_RULES_OVERRIDE "${CMAKE_CURRENT_LIST_DIR}/VbccRules.cmake")
