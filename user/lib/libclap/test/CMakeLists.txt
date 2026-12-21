# --------------------------------------------------------------------------
# libclap_tests: libclap tests
#

serena_add_test(libclap_tests
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libclap
)
