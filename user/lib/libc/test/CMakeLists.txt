# --------------------------------------------------------------------------
# ctest: libc tests
#

serena_add_test(ctest
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libm libdispatch
    BOOT_DISK
)
