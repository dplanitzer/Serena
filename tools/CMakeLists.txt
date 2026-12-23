# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Builds the Serena host tools:
#   diskimage
#   libtool
#   keymap
#   makerom
#
# and puts the executables inside the build/tools folder.
#
# Configure and build with the presets in CMakePresets.json, e.g.:
#   cmake --preset release
#   cmake --build --preset release
#
# On Windows this must be run from a MSVC Developer Command Prompt (Ninja
# picks up cl.exe and link.exe from the environment).
#

cmake_minimum_required(VERSION 3.21)

project(SerenaTools LANGUAGES C)


# --------------------------------------------------------------------------
# Common Directories
#

cmake_path(GET CMAKE_CURRENT_SOURCE_DIR PARENT_PATH SERENA_ROOT_DIR)

set(SERENA_TOOLS_OUTPUT_DIR "${SERENA_ROOT_DIR}/build/tools" CACHE PATH "Directory where the tool executables are placed")

set(KERN_SOURCES_DIR "${SERENA_ROOT_DIR}/kern/src")
set(LIBC_SOURCES_DIR "${SERENA_ROOT_DIR}/user/lib/libc/src")
set(LIBCLAP_DIR "${SERENA_ROOT_DIR}/user/lib/libclap")
set(DISKIMAGE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/diskimage")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${SERENA_TOOLS_OUTPUT_DIR}")


# --------------------------------------------------------------------------
# Common Settings
#

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (Release or Debug)" FORCE)
endif()

# The tools rely on assert() and friends. Don't let the release configuration
# define NDEBUG.
if(MSVC)
    set(CMAKE_C_FLAGS_RELEASE "/O2")
    set(CMAKE_C_FLAGS_DEBUG "/Od /Zi")
else()
    set(CMAKE_C_FLAGS_RELEASE "-O2")
    set(CMAKE_C_FLAGS_DEBUG "-O0 -g")
endif()

# clang complains about missing nullability specifiers in the Serena headers
set(SERENA_HOST_C_OPTIONS
    $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-nullability-completeness>
)


# --------------------------------------------------------------------------
# libclap (host version)
#

file(GLOB LIBCLAP_C_SOURCES CONFIGURE_DEPENDS "${LIBCLAP_DIR}/src/*.c")

add_library(clap_host STATIC ${LIBCLAP_C_SOURCES})
target_include_directories(clap_host
    PUBLIC "${LIBCLAP_DIR}/h"
    PRIVATE "${LIBCLAP_DIR}/src"
)
target_compile_options(clap_host PRIVATE ${SERENA_HOST_C_OPTIONS})


# --------------------------------------------------------------------------
# makerom
#

add_executable(makerom makerom/makerom.c)
target_include_directories(makerom PRIVATE makerom)
target_compile_options(makerom PRIVATE ${SERENA_HOST_C_OPTIONS})
target_link_libraries(makerom PRIVATE clap_host)


# --------------------------------------------------------------------------
# libtool
#

add_executable(libtool libtool/libtool.c libtool/ar.c)
target_include_directories(libtool PRIVATE libtool)
target_compile_options(libtool PRIVATE ${SERENA_HOST_C_OPTIONS})
target_compile_definitions(libtool PRIVATE
    $<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS>
)
target_link_libraries(libtool PRIVATE clap_host)


# --------------------------------------------------------------------------
# keymap
#

add_executable(keymap keymap/keymap.c)
target_include_directories(keymap PRIVATE keymap)
target_compile_options(keymap PRIVATE ${SERENA_HOST_C_OPTIONS})
target_link_libraries(keymap PRIVATE clap_host)


# --------------------------------------------------------------------------
# diskimage
#
# diskimage is made up of three groups of sources:
# dd    the disk driver: kernel file manager, filesystem and SerenaFS sources
#       plus parts of libc ext, compiled for the host. The bridge headers
#       stand in for the kernel headers that can't be used on the host.
# hd    the host driver: host file system, path and threading glue.
# main  the diskimage command line tool itself.
#
# On macOS and Linux each group is compiled with its own settings. On Windows
# all groups share a single set of settings.
#

set(DISKIMAGE_EXT_C_SOURCES
    "${LIBC_SOURCES_DIR}/ext/ckd_llong.c"
    "${LIBC_SOURCES_DIR}/ext/deque.c"
    "${LIBC_SOURCES_DIR}/ext/hash.c"
    "${LIBC_SOURCES_DIR}/ext/log2_ul.c"
    "${LIBC_SOURCES_DIR}/ext/log2_ull.c"
    "${LIBC_SOURCES_DIR}/ext/pow2_ul.c"
    "${LIBC_SOURCES_DIR}/ext/pow2_ull.c"
    "${LIBC_SOURCES_DIR}/ext/queue.c"
)

set(DISKIMAGE_KERN_C_SOURCES
    "${KERN_SOURCES_DIR}/filemanager/FileHierarchy.c"
    "${KERN_SOURCES_DIR}/filemanager/FSOperation_Directory.c"
    "${KERN_SOURCES_DIR}/filemanager/FSOperation_File.c"
    "${KERN_SOURCES_DIR}/filemanager/FSOperation.c"
    "${KERN_SOURCES_DIR}/filemanager/ResolvedPath.c"
    "${KERN_SOURCES_DIR}/filesystem/FSContainer.c"
    "${KERN_SOURCES_DIR}/filesystem/Filesystem.c"
    "${KERN_SOURCES_DIR}/filesystem/Inode.c"
    "${KERN_SOURCES_DIR}/filesystem/PathComponent.c"
    "${KERN_SOURCES_DIR}/handler/Handler.c"
    "${KERN_SOURCES_DIR}/handler/InodeHandler.c"
    "${KERN_SOURCES_DIR}/kernlib/strtobuf.c"
    "${KERN_SOURCES_DIR}/security/perm_check.c"
)

file(GLOB DISKIMAGE_KOBJ_C_SOURCES CONFIGURE_DEPENDS "${KERN_SOURCES_DIR}/kobj/*.c")
file(GLOB DISKIMAGE_SEFS_C_SOURCES CONFIGURE_DEPENDS "${KERN_SOURCES_DIR}/filesystem/serenafs/*.c")
file(GLOB DISKIMAGE_DD_C_SOURCES CONFIGURE_DEPENDS "${DISKIMAGE_DIR}/dd/*.c")
file(GLOB DISKIMAGE_HD_C_SOURCES CONFIGURE_DEPENDS "${DISKIMAGE_DIR}/hd/*.c")
file(GLOB DISKIMAGE_C_SOURCES CONFIGURE_DEPENDS "${DISKIMAGE_DIR}/*.c")


add_library(diskimage_dd OBJECT
    ${DISKIMAGE_EXT_C_SOURCES}
    ${DISKIMAGE_KERN_C_SOURCES}
    ${DISKIMAGE_KOBJ_C_SOURCES}
    ${DISKIMAGE_SEFS_C_SOURCES}
    ${DISKIMAGE_DD_C_SOURCES}
)
add_library(diskimage_hd OBJECT ${DISKIMAGE_HD_C_SOURCES})
add_executable(diskimage
    ${DISKIMAGE_C_SOURCES}
    $<TARGET_OBJECTS:diskimage_dd>
    $<TARGET_OBJECTS:diskimage_hd>
)
target_link_libraries(diskimage PRIVATE clap_host)

if(MSVC)
    foreach(tgt diskimage_dd diskimage_hd diskimage)
        target_include_directories(${tgt} PRIVATE
            "${DISKIMAGE_DIR}"
            "${DISKIMAGE_DIR}/dd/bridge"
            "${LIBCLAP_DIR}/h"
            "${KERN_SOURCES_DIR}"
        )
        target_compile_definitions(${tgt} PRIVATE
            ___STDC_HOSTED__=1
            __KERNEL__=1
            __DISKIMAGE__=1
            __TRY_BANG_LOD=2
            _CRT_DECLARE_NONSTDC_NAMES=0
        )
        target_compile_options(${tgt} PRIVATE /experimental:c11atomics)
        set_target_properties(${tgt} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    endforeach()

    # setargv.obj makes the C runtime expand wildcards on the command line
    target_link_options(diskimage PRIVATE setargv.obj)
else()
    foreach(tgt diskimage_dd diskimage_hd diskimage)
        target_compile_options(${tgt} PRIVATE ${SERENA_HOST_C_OPTIONS})
        set_target_properties(${tgt} PROPERTIES
            C_STANDARD 99
            C_STANDARD_REQUIRED ON
            C_EXTENSIONS OFF
        )
    endforeach()

    target_include_directories(diskimage_dd PRIVATE
        "${DISKIMAGE_DIR}"
        "${LIBCLAP_DIR}/h"
        "${DISKIMAGE_DIR}/dd/bridge"
        "${KERN_SOURCES_DIR}"
    )
    target_compile_definitions(diskimage_dd PRIVATE
        ___STDC_HOSTED__=1
        __KERNEL__=1
        __DISKIMAGE__=1
        __TRY_BANG_LOD=2
        _ANSI_SOURCE=1
    )

    target_include_directories(diskimage_hd PRIVATE
        "${DISKIMAGE_DIR}"
    )

    target_include_directories(diskimage PRIVATE
        "${DISKIMAGE_DIR}"
        "${LIBCLAP_DIR}/h"
        "${DISKIMAGE_DIR}/dd/bridge"
    )
    target_compile_definitions(diskimage PRIVATE
        __DISKIMAGE__=1
        __TRY_BANG_LOD=2
        _ANSI_SOURCE=1
    )
endif()
