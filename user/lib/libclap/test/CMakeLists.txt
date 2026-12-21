# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# libclap_tests: libclap tests
#

serena_add_test(libclap_tests
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libclap
)
