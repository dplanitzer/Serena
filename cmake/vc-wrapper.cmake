# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Runs vc with a private directory for its temporary files and turns the
# dependency file that vbcc writes into a depfile for Ninja.
#
# vc names its temporary files 'vbcc<counter>' and places them in the TEMP
# directory. Every vc process starts with the same counter value and so vc
# processes that run in parallel (as Ninja does) overwrite each other's
# temporary files. This script gives each vc invocation its own temporary
# directory.
#
# Usage:
#   cmake -DSERENA_VC_TEMP_DIR=<dir> -P vc-wrapper.cmake -- <vc> <args...>
#
# These arguments are handled here and are not passed to vc:
#   --serena-depfile=<file>     write a Ninja depfile to <file>
#   --serena-depobj=<object>    the target name in the depfile
#   --serena-vbcc-has-depfile   vbcc supports the -depfile option
#
# With --serena-depfile vc runs with '-deps -deps-for-libs'. vbcc then writes
# a make-style dependency line to a '.dep' file. This file is written to the
# temporary directory if vbcc supports the -depfile option. This way multiple
# compilations of the same source file may run at the same time (eg a release
# and a debug build, or libc and libsc).
#
# Otherwise the location of the '.dep' file depends on the vbcc version. This
# script looks for it in the temporary directory, next to the source file and in
# the current directory. The '.dep' file is removed after its contents have been
# copied to the depfile.
#

if(NOT SERENA_VC_TEMP_DIR)
    message(FATAL_ERROR "SERENA_VC_TEMP_DIR is not set")
endif()

# Collect the command line that follows '--'
set(command "")
set(depfile "")
set(depobj "")
set(vbcc_has_depfile FALSE)
set(is_command_arg FALSE)
math(EXPR last_arg_idx "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last_arg_idx})
    set(arg "${CMAKE_ARGV${i}}")
    if(is_command_arg)
        if(arg MATCHES "^--serena-depfile=(.*)$")
            set(depfile "${CMAKE_MATCH_1}")
        elseif(arg MATCHES "^--serena-depobj=(.*)$")
            set(depobj "${CMAKE_MATCH_1}")
        elseif(arg STREQUAL "--serena-vbcc-has-depfile")
            set(vbcc_has_depfile TRUE)
        else()
            list(APPEND command "${arg}")
        endif()
    elseif(arg STREQUAL "--")
        set(is_command_arg TRUE)
    endif()
endforeach()

if(NOT command)
    message(FATAL_ERROR "No command given")
endif()

cmake_path(ABSOLUTE_PATH SERENA_VC_TEMP_DIR NORMALIZE OUTPUT_VARIABLE temp_dir)
file(TO_NATIVE_PATH "${temp_dir}" native_temp_dir)

file(REMOVE_RECURSE "${temp_dir}")
file(MAKE_DIRECTORY "${temp_dir}")

set(ENV{TEMP} "${native_temp_dir}")
set(ENV{TMP} "${native_temp_dir}")
set(ENV{TMPDIR} "${native_temp_dir}")


# Possible locations of the vbcc dependency file outside the temporary
# directory if vbcc doesn't support -depfile. Remember which of them exist already so that an unrelated file
# is never taken (or removed).
set(dep_candidates "")
if(depfile)
    list(GET command -1 source)
endif()
if(depfile AND NOT vbcc_has_depfile)
    cmake_path(ABSOLUTE_PATH source NORMALIZE OUTPUT_VARIABLE source_abs)
    cmake_path(GET source_abs PARENT_PATH source_dir)
    cmake_path(GET source_abs FILENAME source_name)
    cmake_path(GET source_abs STEM LAST_ONLY source_stem)

    foreach(dir IN ITEMS "${source_dir}" "${CMAKE_CURRENT_BINARY_DIR}")
        foreach(name IN ITEMS "${source_stem}.dep" "${source_name}.dep")
            list(APPEND dep_candidates "${dir}/${name}")
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES dep_candidates)

    set(i 0)
    foreach(candidate IN LISTS dep_candidates)
        if(EXISTS "${candidate}")
            file(TIMESTAMP "${candidate}" before_${i} "%s")
        else()
            set(before_${i} "")
        endif()
        math(EXPR i "${i} + 1")
    endforeach()
endif()

if(depfile)
    set(dep_options -deps -deps-for-libs)
    if(vbcc_has_depfile)
        # Use the relative path that we were given since vc passes this option on
        # without quoting it
        file(TO_CMAKE_PATH "${SERENA_VC_TEMP_DIR}/vbcc.dep" vbcc_dep_file)
        list(APPEND dep_options "-depfile=${vbcc_dep_file}")
    endif()

    # The vc config file option (+file) has to stay the first option
    list(GET command 1 first_option)
    if(first_option MATCHES "^\\+")
        list(INSERT command 2 ${dep_options})
    else()
        list(INSERT command 1 ${dep_options})
    endif()
endif()


execute_process(COMMAND ${command} RESULT_VARIABLE result)


if(depfile AND "${result}" STREQUAL "0")
    # Find the file that vbcc wrote
    set(dep_file "")
    set(dep_file_is_ours FALSE)
    file(GLOB temp_dep_files "${temp_dir}/*.dep")
    if(temp_dep_files)
        list(GET temp_dep_files 0 dep_file)
    else()
        set(i 0)
        foreach(candidate IN LISTS dep_candidates)
            if(EXISTS "${candidate}")
                file(TIMESTAMP "${candidate}" after "%s")
                if(NOT "${after}" STREQUAL "${before_${i}}")
                    set(dep_file "${candidate}")
                    set(dep_file_is_ours TRUE)
                    break()
                endif()
            endif()
            math(EXPR i "${i} + 1")
        endforeach()
    endif()

    # The prerequisites of the make-style rule
    set(deps "")
    if(dep_file)
        file(READ "${dep_file}" content)
        if(dep_file_is_ours)
            file(REMOVE "${dep_file}")
        endif()

        # Join continuation lines
        string(REGEX REPLACE "\\\\\r?\n" " " content "${content}")
        # Drop the target. The colon of a drive letter is never followed by
        # white space.
        string(REGEX REPLACE "^[^\n]*:[ \t]" "" content "${content}")
        # Escaped spaces, then Windows path separators
        string(REPLACE "\\ " "<SERENA_SPACE>" content "${content}")
        string(REPLACE "\\" "/" content "${content}")
        string(REGEX MATCHALL "[^ \t\r\n]+" deps "${content}")
    else()
        message(WARNING "vc-wrapper: vbcc wrote no dependency file for '${source}'. Header changes will not rebuild it.")
        set(deps "${source}")
    endif()

    if(NOT depobj)
        list(FIND command "-o" o_idx)
        math(EXPR o_idx "${o_idx} + 1")
        list(GET command ${o_idx} depobj)
    endif()

    string(REPLACE " " "\\ " out "${depobj}")
    string(APPEND out ":")
    foreach(dep IN LISTS deps)
        string(REPLACE "<SERENA_SPACE>" "\\ " dep "${dep}")
        string(APPEND out " \\\n  ${dep}")
    endforeach()
    string(APPEND out "\n")
    file(WRITE "${depfile}" "${out}")
endif()

file(REMOVE_RECURSE "${temp_dir}")

if(NOT "${result}" STREQUAL "0")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.29)
        cmake_language(EXIT 1)
    else()
        message(FATAL_ERROR "vc failed: ${result}")
    endif()
endif()
