# --------------------------------------------------------------------------
# libm_tests: libm tests
#

serena_add_test(libm_tests
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libm
)
