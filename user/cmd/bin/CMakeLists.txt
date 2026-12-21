# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Small single-file commands. Every .c file is its own command.
#

serena_add_command(copy FILES copy.c LINK libclap)
serena_add_command(cpu FILES cpu.c LINK libclap)
serena_add_command(delete FILES delete.c LINK libclap)
serena_add_command(login FILES login.c LINK libflowterm)
serena_add_command(makedir FILES makedir.c LINK libclap)
serena_add_command(rename FILES rename.c LINK libclap)
serena_add_command(touch FILES touch.c LINK libclap)
serena_add_command(type FILES type.c LINK libclap)
