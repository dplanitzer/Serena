# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Command lines for compiling, archiving and linking with vbcc. CMake loads
# this file through CMAKE_USER_MAKE_RULES_OVERRIDE (see
# toolchain-vbcc-m68k.cmake).
#
# All compiler options (vc config file, optimization, defines, warnings) are
# set per target by serena_apply_flavor() in SerenaFunctions.cmake. The vc
# config file option (+file) must be the first option and so the global flag
# variables are kept empty.
#

set(CMAKE_C_OUTPUT_EXTENSION .o)

set(CMAKE_C_FLAGS_INIT "")
set(CMAKE_C_FLAGS_DEBUG_INIT "")
set(CMAKE_C_FLAGS_RELEASE_INIT "")
set(CMAKE_C_FLAGS_MINSIZEREL_INIT "")
set(CMAKE_C_FLAGS_RELWITHDEBINFO_INIT "")

# vc runs through vc-wrapper.cmake which gives every vc invocation its own
# directory for temporary files (<OBJECT>.tmp). Otherwise vc processes that
# run in parallel overwrite each other's temporary files.
set(CMAKE_C_COMPILE_OBJECT "\"${CMAKE_COMMAND}\" -DSERENA_VC_TEMP_DIR=<OBJECT>.tmp -P \"${CMAKE_CURRENT_LIST_DIR}/vc-wrapper.cmake\" -- <CMAKE_C_COMPILER> <FLAGS> <DEFINES> <INCLUDES> -c -o <OBJECT> <SOURCE>")

# Header dependencies: CMake appends these flags to <FLAGS>. vc-wrapper.cmake
# removes them from the vc command line, runs vc with -deps -deps-for-libs and
# converts the dependency file that vbcc writes into a depfile for Ninja.
set(CMAKE_DEPFILE_FLAGS_C "--serena-depfile=<DEP_FILE> --serena-depobj=<OBJECT>")

# Some vbcc versions accept '-depfile=<file>'. The official 0.9h release doesn't:
# it stops with an error and always writes the dependency file next to the source
# file. Compilations of the same source file that run at the same time may then
# lose their header dependencies. There are 0.9h builds with and without this
# option and so the version number doesn't tell. Try it out instead.
set(_serena_probe_dir "${CMAKE_BINARY_DIR}/CMakeFiles/serena-vbcc-probe")
file(REMOVE_RECURSE "${_serena_probe_dir}")
file(MAKE_DIRECTORY "${_serena_probe_dir}")
file(WRITE "${_serena_probe_dir}/probe.c" "int probe;\n")
execute_process(
    COMMAND "${SERENA_VBCCM68K}" -quiet -deps -depfile=supported.dep probe.c -o=probe.asm
    WORKING_DIRECTORY "${_serena_probe_dir}"
    OUTPUT_QUIET ERROR_QUIET
)
if(EXISTS "${_serena_probe_dir}/supported.dep")
    string(APPEND CMAKE_DEPFILE_FLAGS_C " --serena-vbcc-has-depfile")
else()
    message(STATUS "vbcc does not support -depfile. Don't run more than one build at the same time.")
endif()
file(REMOVE_RECURSE "${_serena_probe_dir}")
unset(_serena_probe_dir)

set(CMAKE_C_DEPFILE_FORMAT gcc)
set(CMAKE_C_DEPENDS_USE_COMPILER TRUE)


# Static libraries are created with the Serena libtool
set(CMAKE_STATIC_LIBRARY_PREFIX "")
set(CMAKE_STATIC_LIBRARY_SUFFIX ".a")
set(CMAKE_C_CREATE_STATIC_LIBRARY "<CMAKE_AR> create <TARGET> <OBJECTS>")
set(CMAKE_C_ARCHIVE_CREATE "<CMAKE_AR> create <TARGET> <OBJECTS>")
set(CMAKE_C_ARCHIVE_APPEND "<CMAKE_AR> add <TARGET> <OBJECTS>")
set(CMAKE_C_ARCHIVE_FINISH "")


# Executables and the kernel are linked with vlink. The output format and
# linker script are set per target with link options.
set(CMAKE_EXECUTABLE_SUFFIX "")
set(CMAKE_C_LINK_EXECUTABLE "<CMAKE_LINKER> <LINK_FLAGS> -o <TARGET> <OBJECTS> <LINK_LIBRARIES>")


# CMake passes the list of object files in a file if a command line would get
# too long (only happens on Windows). vlink and libtool read such a file with
# the -F option.
set(CMAKE_C_RESPONSE_FILE_LINK_FLAG "-F ")
