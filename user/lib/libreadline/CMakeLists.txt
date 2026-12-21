# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# libreadline: line editing
#

serena_add_library(libreadline
    PUBLIC_INCLUDES h
    PRIVATE_INCLUDES src
    LINK libflowterm libc
)

serena_add_package(libreadline DIR src)
