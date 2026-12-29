# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# shell: the Serena shell (see README.md)
#

serena_add_command(shell
    PACKAGES . builtins
    INCLUDES .
    LINK libflowterm libreadline libdispatch
)
