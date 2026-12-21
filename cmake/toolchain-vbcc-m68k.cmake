# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# CMake toolchain file for building Serena OS with the vbcc tool chain:
#   vc              C compiler driver (C sources)
#   vasmm68k_mot    assembler (.s sources, enabled as the 'VASM' language)
#   vlink           linker
#   libtool         Serena host tool that creates static libraries
#
# Expects that:
# - the environment variable 'VBCC' points to the vbcc tool chain directory.
#   Eg VBCC='C:\Program Files\vbcc'
# - the vbcc tool chain 'bin' folder is listed in the PATH environment
#   variable (vc invokes vbccm68k and vasmm68k_mot by name).
# - the Serena host tools have been built and are stored in build/tools
#   (see tools/README.md).
#

cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH SERENA_ROOT_DIR)

# The vc configuration files call host specific commands (eg 'del' vs 'rm')
if(CMAKE_HOST_WIN32)
    set(SERENA_VC_CONFIG_APP "${SERENA_ROOT_DIR}/tools/etc/m68k-app-windows.vcfg")
    set(SERENA_VC_CONFIG_KERN "${SERENA_ROOT_DIR}/tools/etc/m68k-kern-windows.vcfg")
else()
    set(SERENA_VC_CONFIG_APP "${SERENA_ROOT_DIR}/tools/etc/m68k-app-posix.vcfg")
    set(SERENA_VC_CONFIG_KERN "${SERENA_ROOT_DIR}/tools/etc/m68k-kern-posix.vcfg")
endif()


# --------------------------------------------------------------------------
# Serena host tools
#

set(SERENA_TOOLS_DIR "${SERENA_ROOT_DIR}/build/tools" CACHE PATH "Directory that contains the Serena host tools")

# NO_DEFAULT_PATH: macOS has an unrelated /usr/bin/libtool
find_program(SERENA_LIBTOOL libtool HINTS "${SERENA_TOOLS_DIR}" NO_DEFAULT_PATH)
find_program(SERENA_MAKEROM makerom HINTS "${SERENA_TOOLS_DIR}" NO_DEFAULT_PATH)
find_program(SERENA_DISKIMAGE diskimage HINTS "${SERENA_TOOLS_DIR}" NO_DEFAULT_PATH)

if(NOT SERENA_LIBTOOL OR NOT SERENA_MAKEROM OR NOT SERENA_DISKIMAGE)
    message(FATAL_ERROR "The Serena host tools were not found in '${SERENA_TOOLS_DIR}'. Build them first (see tools/README.md).")
endif()


# vbcc and the compiler settings
include("${CMAKE_CURRENT_LIST_DIR}/VbccToolchain.cmake")
