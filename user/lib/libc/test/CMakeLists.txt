# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# ctest: libc tests
#

# The debug version of ctest doesn't fit on the boot disk
set(ctest_boot_disk BOOT_DISK)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(ctest_boot_disk "")
endif()

serena_add_test(ctest
    C_OPTIONS -dontwarn=208$<COMMA>214
    LINK libm libdispatch
    ${ctest_boot_disk}
)
