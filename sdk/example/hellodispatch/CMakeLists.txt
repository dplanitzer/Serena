# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# hellodispatch: Serena SDK example
#
# Expects that the following environment variables are defined:
#
# VBCC        path to the root directory of the VBCC toolchain. Its 'bin'
#             folder has to be listed in PATH
# SERENA_SDK  path to the Serena SDK root directory. Only needed if this
#             project is moved out of the SDK 'example' folder
#
# Build the program and a floppy disk image with the program on it:
#
#   cmake --preset release
#   cmake --build --preset release
#   cmake --build --preset release --target adf
#
# The results are stored in build/release.
#

cmake_minimum_required(VERSION 3.21)

if(NOT CMAKE_TOOLCHAIN_FILE)
    if(DEFINED ENV{SERENA_SDK})
        file(TO_CMAKE_PATH "$ENV{SERENA_SDK}" sdk_dir)
    else()
        get_filename_component(sdk_dir "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
    endif()
    set(CMAKE_TOOLCHAIN_FILE "${sdk_dir}/cmake/toolchain-serena.cmake" CACHE FILEPATH "Serena SDK toolchain file")
endif()

project(hellodispatch LANGUAGES C)

include(SerenaSdk)


serena_add_program(hellodispatch LINK libdispatch)

serena_add_disk_image(adf
    OUTPUT hello_disk.adf
    LABEL "Hello FD"
    PROGRAMS hellodispatch
)
