# --------------------------------------------------------------------------
# shell: the Serena shell (see README.md)
#

serena_add_command(shell
    PACKAGES . builtins
    INCLUDES .
    LINK libflowterm libreadline libclap
)
