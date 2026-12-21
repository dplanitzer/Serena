# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# dqtest: libdispatch tests
#

serena_add_test(dqtest
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libdispatch
)
