# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Defines the 'VASM' language: m68k assembly in Motorola syntax (.s files)
# assembled with vasmm68k_mot. The toolchain file sets CMAKE_VASM_COMPILER.
#

if(NOT CMAKE_VASM_COMPILER)
    find_program(CMAKE_VASM_COMPILER vasmm68k_mot)
endif()
mark_as_advanced(CMAKE_VASM_COMPILER)

if(NOT CMAKE_VASM_COMPILER)
    message(FATAL_ERROR "The vasm assembler (vasmm68k_mot) was not found.")
endif()

set(CMAKE_VASM_COMPILER_ENV_VAR "VASM")

configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/CMakeVASMCompiler.cmake.in"
    "${CMAKE_PLATFORM_INFO_DIR}/CMakeVASMCompiler.cmake"
    @ONLY
)
