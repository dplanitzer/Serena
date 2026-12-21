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

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR m68k)

cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH SERENA_ROOT_DIR)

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
