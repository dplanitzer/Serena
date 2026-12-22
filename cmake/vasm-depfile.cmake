# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Converts a dependency file that vasm has written into a depfile for Ninja.
#
# vasm puts paths that contain spaces in double quotes. Ninja expects that the
# spaces are escaped with a backslash instead.
#
# Usage:
#   cmake -DSERENA_DEPFILE=<file> -P vasm-depfile.cmake
#

file(READ "${SERENA_DEPFILE}" content)
string(REGEX MATCHALL "\"[^\"]*\"" quoted_paths "${content}")

foreach(quoted_path IN LISTS quoted_paths)
    string(REPLACE "\"" "" path "${quoted_path}")
    string(REPLACE " " "\\ " path "${path}")
    string(REPLACE "${quoted_path}" "${path}" content "${content}")
endforeach()

file(WRITE "${SERENA_DEPFILE}" "${content}")
