# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# CMake toolchain file for building Serena programs with the Serena SDK and
# the vbcc tool chain.
#
# Expects that:
# - the environment variable 'VBCC' points to the vbcc tool chain directory.
#   Eg VBCC='C:\Program Files\vbcc'
# - the vbcc tool chain 'bin' folder is listed in the PATH environment
#   variable (vc invokes vbccm68k and vasmm68k_mot by name).
#

cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH SERENA_SDK_DIR)


# --------------------------------------------------------------------------
# Serena host tools
#

include("${CMAKE_CURRENT_LIST_DIR}/SerenaHostName.cmake")
set(SERENA_TOOLS_DIR "${SERENA_SDK_DIR}/bin/${SERENA_HOST_NAME}")

# NO_DEFAULT_PATH: macOS has an unrelated /usr/bin/libtool
find_program(SERENA_LIBTOOL libtool HINTS "${SERENA_TOOLS_DIR}" NO_DEFAULT_PATH)
find_program(SERENA_DISKIMAGE diskimage HINTS "${SERENA_TOOLS_DIR}" NO_DEFAULT_PATH)

if(NOT SERENA_LIBTOOL OR NOT SERENA_DISKIMAGE)
    message(FATAL_ERROR "The Serena host tools were not found in '${SERENA_TOOLS_DIR}'. Was this SDK built for a different host?")
endif()


# The vc configuration files call host specific commands (eg 'del' vs 'rm')
if(CMAKE_HOST_WIN32)
    set(SERENA_VC_CONFIG_APP "${SERENA_SDK_DIR}/conf/m68k-app-windows.vcfg")
else()
    set(SERENA_VC_CONFIG_APP "${SERENA_SDK_DIR}/conf/m68k-app-posix.vcfg")
endif()


# vbcc and the compiler settings
include("${CMAKE_CURRENT_LIST_DIR}/VbccToolchain.cmake")
