# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# libreadline_tests: libreadline tests
#

serena_add_test(libreadline_tests
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libreadline
)
