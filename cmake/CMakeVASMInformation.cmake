# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Command line for assembling .s files with vasm. The assembler options are
# set per target by serena_apply_flavor() in SerenaFunctions.cmake.
#

set(CMAKE_VASM_OUTPUT_EXTENSION .o)
set(CMAKE_INCLUDE_FLAG_VASM "-I")

if(NOT CMAKE_VASM_COMPILE_OBJECT)
    set(CMAKE_VASM_COMPILE_OBJECT "<CMAKE_VASM_COMPILER> <FLAGS> <DEFINES> <INCLUDES> -o <OBJECT> <SOURCE>")

    # Ninja can't read the depfile that vasm writes if a path contains spaces
    if("${CMAKE_SOURCE_DIR}${CMAKE_BINARY_DIR}${CMAKE_CURRENT_LIST_DIR}" MATCHES " ")
        list(APPEND CMAKE_VASM_COMPILE_OBJECT "\"${CMAKE_COMMAND}\" -DSERENA_DEPFILE=<DEP_FILE> -P \"${CMAKE_CURRENT_LIST_DIR}/vasm-depfile.cmake\"")
    endif()
endif()

# Header dependencies: vasm writes a make-style depfile while it assembles.
# -dependall also lists include files that were found through an absolute
# include path (all of ours).
set(CMAKE_DEPFILE_FLAGS_VASM "-dependall=make -depfile <DEP_FILE>")
set(CMAKE_VASM_DEPFILE_FORMAT gcc)
set(CMAKE_VASM_DEPENDS_USE_COMPILER TRUE)

set(CMAKE_VASM_INFORMATION_LOADED 1)
