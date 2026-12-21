# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# libflowterm: terminal control
#

serena_add_library(libflowterm
    PUBLIC_INCLUDES h
    PRIVATE_INCLUDES src
    LINK libc
)

serena_add_package(libflowterm DIR src)
