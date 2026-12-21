# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Functions for building Serena programs, libraries and disk images with the
# Serena SDK. Use it like this:
#
#   project(foo LANGUAGES C)        add VASM if there are .s files
#   include(SerenaSdk)
#   serena_add_program(foo LINK libdispatch)
#
# The project has to use the toolchain file toolchain-serena.cmake.
#
# Every library in the SDK 'lib' folder is available as a target with the name
# of the library file: libc, libm, libclap, libdispatch, etc.
#

if(NOT SERENA_SDK_DIR)
    message(FATAL_ERROR "The Serena SDK toolchain file (toolchain-serena.cmake) is not in use.")
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (Release or Debug)" FORCE)
endif()


# --------------------------------------------------------------------------
# SDK libraries
#

file(GLOB _serena_lib_files "${SERENA_SDK_DIR}/lib/*.a")
foreach(_serena_lib_file IN LISTS _serena_lib_files)
    cmake_path(GET _serena_lib_file STEM _serena_lib)
    if(NOT TARGET ${_serena_lib})
        add_library(${_serena_lib} STATIC IMPORTED GLOBAL)
        set_target_properties(${_serena_lib} PROPERTIES IMPORTED_LOCATION "${_serena_lib_file}")
        # Every library needs libc
        if(NOT _serena_lib STREQUAL "libc")
            set_target_properties(${_serena_lib} PROPERTIES INTERFACE_LINK_LIBRARIES libc)
        endif()
    endif()
endforeach()
if(TARGET libreadline)
    set_target_properties(libreadline PROPERTIES INTERFACE_LINK_LIBRARIES "libflowterm;libc")
endif()


# --------------------------------------------------------------------------
# Internal: sets the sources, include dirs and compiler options of <target>
#
function(_serena_setup_target target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;INCLUDES;DEFINES;C_OPTIONS")

    if(NOT arg_SOURCES)
        file(GLOB arg_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.c" "${CMAKE_CURRENT_SOURCE_DIR}/*.s")
    endif()
    if(NOT arg_SOURCES)
        message(FATAL_ERROR "${target} has no source files")
    endif()

    set(c "$<COMPILE_LANGUAGE:C>")
    set(asm "$<COMPILE_LANGUAGE:VASM>")
    set(debug "$<CONFIG:Debug>")

    target_sources(${target} PRIVATE ${arg_SOURCES})
    target_include_directories(${target} PRIVATE ${arg_INCLUDES} "${SERENA_SDK_DIR}/include")
    # The vc config file (+file) has to be the first option
    # Note that debug builds do not use -g: the debug info would be stripped by
    # vlink -s anyway and vlink fails with error 53 if it strips the debug
    # sections of object files compiled with -g.
    target_compile_options(${target} PRIVATE
        "$<${c}:+${SERENA_VC_CONFIG_APP};-c99;-cpp-comments>"
        "$<$<AND:${c},${debug}>:-O0>"
        "$<$<AND:${c},$<NOT:${debug}>>:-O3;-size>"
        "$<${asm}:-Felf;-quiet;-nosym;-spaces;-m68060;-DTARGET_CPU_68020;-DMACHINE_AMIGA>"
    )
    # The SDK headers use these to select machine specific declarations
    target_compile_definitions(${target} PRIVATE "$<${c}:TARGET_CPU_68020=1;MACHINE_AMIGA>")
    if(arg_C_OPTIONS)
        target_compile_options(${target} PRIVATE "$<${c}:${arg_C_OPTIONS}>")
    endif()
    if(arg_DEFINES)
        target_compile_definitions(${target} PRIVATE "$<${c}:${arg_DEFINES}>")
    endif()
endfunction()


# --------------------------------------------------------------------------
# serena_add_program(<name>
#     [SOURCES <file>...]           default: all .c and .s files in the
#                                   current source directory
#     [INCLUDES <dir>...]           additional include dirs
#     [DEFINES <define>...]         C preprocessor defines
#     [C_OPTIONS <option>...]       additional compiler options
#     [LINK <library>...])          libraries (libc is always linked)
#
# Declares a program.
#
function(serena_add_program name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;INCLUDES;DEFINES;C_OPTIONS;LINK")

    set(app_ld "${SERENA_SDK_DIR}/conf/app.ld")
    set(cstart_file "${SERENA_SDK_DIR}/lib/_cstart.o")

    add_executable(${name})
    _serena_setup_target(${name}
        SOURCES ${arg_SOURCES}
        INCLUDES ${arg_INCLUDES}
        DEFINES ${arg_DEFINES}
        C_OPTIONS ${arg_C_OPTIONS}
    )
    set_target_properties(${name} PROPERTIES
        LINKER_LANGUAGE C
        LINK_DEPENDS "${app_ld};${cstart_file}"
    )

    # _cstart.o must be the first object file. The link options come before
    # the object files on the vlink command line.
    target_link_options(${name} PRIVATE -bataritos -T "${app_ld}" -s "${cstart_file}")

    # libc has to come after all other libraries
    if(arg_LINK)
        list(REMOVE_ITEM arg_LINK libc)
    endif()
    target_link_libraries(${name} PRIVATE ${arg_LINK} libc)
endfunction()


# --------------------------------------------------------------------------
# serena_add_library(<name>
#     [SOURCES <file>...]           default: all .c and .s files in the
#                                   current source directory
#     [PUBLIC_INCLUDES <dir>...]    include dirs of the library and its users
#     [INCLUDES <dir>...]           include dirs of the library only
#     [DEFINES <define>...]         C preprocessor defines
#     [C_OPTIONS <option>...]       additional compiler options
#     [LINK <library>...])          libraries this library depends on
#
# Declares a static library. The library file is called <name>.a.
#
function(serena_add_library name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;PUBLIC_INCLUDES;INCLUDES;DEFINES;C_OPTIONS;LINK")

    add_library(${name} STATIC)
    _serena_setup_target(${name}
        SOURCES ${arg_SOURCES}
        INCLUDES ${arg_INCLUDES}
        DEFINES ${arg_DEFINES}
        C_OPTIONS ${arg_C_OPTIONS}
    )
    set_target_properties(${name} PROPERTIES LINKER_LANGUAGE C)
    target_include_directories(${name} PUBLIC ${arg_PUBLIC_INCLUDES})
    if(arg_LINK)
        list(REMOVE_ITEM arg_LINK libc)
    endif()
    target_link_libraries(${name} PUBLIC ${arg_LINK} libc)
endfunction()


# --------------------------------------------------------------------------
# serena_add_disk_image(<name>
#     OUTPUT <file name>            e.g. hello_disk.adf
#     LABEL <label>                 volume label
#     PROGRAMS <program>...)        programs that are copied to the disk
#
# Declares the target <name> which creates an Amiga DD floppy disk image in the
# current binary directory and copies the programs to its root directory. The
# target is not part of 'all'.
#
function(serena_add_disk_image name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "OUTPUT;LABEL" "PROGRAMS")

    if(NOT arg_OUTPUT OR NOT arg_LABEL OR NOT arg_PROGRAMS)
        message(FATAL_ERROR "serena_add_disk_image: OUTPUT, LABEL and PROGRAMS are required")
    endif()

    set(image "${CMAKE_CURRENT_BINARY_DIR}/${arg_OUTPUT}")
    set(push_commands "")
    foreach(program IN LISTS arg_PROGRAMS)
        list(APPEND push_commands
            COMMAND "${SERENA_DISKIMAGE}" -d "${image}" push -m=rwxr-xr-x -o=1000:1000 "$<TARGET_FILE:${program}>" /
        )
    endforeach()

    add_custom_command(
        OUTPUT "${image}"
        COMMAND "${SERENA_DISKIMAGE}" -d "${image}" create --force adf-dd
        COMMAND "${SERENA_DISKIMAGE}" -d "${image}" format sefs --label "${arg_LABEL}"
        ${push_commands}
        DEPENDS ${arg_PROGRAMS} "${SERENA_DISKIMAGE}"
        COMMENT "Making ${arg_OUTPUT}"
        VERBATIM
    )
    add_custom_target(${name} DEPENDS "${image}")
endfunction()
