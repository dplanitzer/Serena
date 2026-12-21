# --------------------------------------------------------------------------
# flowterm_test: libflowterm tests
#

serena_add_test(flowterm_test
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libflowterm
)
