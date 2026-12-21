# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# libgd_tests: libgd tests (they also use private libgd headers)
#

serena_add_test(libgd_tests
    INCLUDES ../src
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libgd
)
