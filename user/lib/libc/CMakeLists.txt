# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# libc: the C library for user space programs (hosted)
# libsc: the kernel-safe subset of libc that is linked into the kernel
#        (freestanding)
# _cstart.o: the _start() function of user space programs
#

set(LIBM_HEADERS_DIR "${SERENA_USER_LIB_DIR}/libm/h")


#============================================================================
# libc
#============================================================================

serena_add_library(libc
    PUBLIC_INCLUDES h "${SERENA_KERNEL_HEADERS_DIR}"
    PRIVATE_INCLUDES src
)

serena_add_package(libc DIR src/arch/m68k
    EXCLUDE memcpy.s memmove.s memset.s
)
serena_add_package(libc DIR src/arch/m68k-vbcc
    FILES
        divmod64_kei.s
        intflt_kei.s
        mul64_kei.s
        rshlsh64_kei.s
)
serena_add_package(libc DIR src/ext
    EXCLUDE _divmod64.c
    DEFINES __IEEE_BIG_ENDIAN=1 _NO_LONGDBL=1
    INCLUDES "${LIBM_HEADERS_DIR}"
)
serena_add_package(libc DIR src/ieeefp
    DEFINES __IEEE_BIG_ENDIAN=1 NO_BF96=1 MULTIPLE_THREADS=1
    INCLUDES "${LIBM_HEADERS_DIR}"
)
serena_add_package(libc DIR src/locale)
serena_add_package(libc DIR src/malloc)
serena_add_package(libc DIR src/stdio)
serena_add_package(libc DIR src/stdlib)
serena_add_package(libc DIR src/string
    FILES
        ctype.c
        memchr.c
        memcmp.c
        memxxx_kei.c
        strcat.c
        strchr.c
        strcmp.c
        strcoll.c
        strcpy.c
        strdup.c
        strerror.c
        strlen.c
        strncat.c
        strncat_x.c
        strncmp.c
        strncpy.c
        strncpy_x.c
        strndup.c
        strnlen.c
        strnlen_s.c
        strrchr.c
        strstr.c
        strtok.c
        strxfrm.c
)
serena_add_package(libc DIR src/synch)
serena_add_package(libc DIR src/serena)
serena_add_package(libc DIR src/signal)
serena_add_package(libc DIR src/time)
serena_add_package(libc DIR src/fs)
serena_add_package(libc DIR src/host)
serena_add_package(libc DIR src/path)
serena_add_package(libc DIR src/proc)
serena_add_package(libc DIR src/vcpu)
serena_add_package(libc DIR src/mb)
serena_add_package(libc DIR src/wcs)


# --------------------------------------------------------------------------
# _cstart.o
#
# Compiled as an object library and then copied to the product 'lib' folder
# where user space programs (and SDK users) pick it up.
#

set(CSTART_FILE "${SERENA_PRODUCT_LIB_DIR}/_cstart.o")

add_library(libc_cstart OBJECT src/_cstart.c)
serena_apply_flavor(libc_cstart USER)
target_include_directories(libc_cstart PRIVATE h "${SERENA_KERNEL_HEADERS_DIR}" src)

add_custom_command(
    OUTPUT "${CSTART_FILE}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${SERENA_PRODUCT_LIB_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_OBJECTS:libc_cstart>" "${CSTART_FILE}"
    DEPENDS libc_cstart "$<TARGET_OBJECTS:libc_cstart>"
    COMMENT "Copying _cstart.o"
    VERBATIM
)
add_custom_target(libc_cstart_file DEPENDS "${CSTART_FILE}")
add_dependencies(libc libc_cstart_file)

set_property(TARGET libc APPEND PROPERTY SERENA_CLEAN_FILES
    "${CSTART_FILE}"
    "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/libc_cstart.dir"
)

# User space programs are linked with this file
set_property(GLOBAL PROPERTY SERENA_CSTART_FILE "${CSTART_FILE}")


#============================================================================
# libsc
#============================================================================

serena_add_library(libsc
    FLAVOR LIBSC
    PUBLIC_INCLUDES h "${SERENA_KERNEL_HEADERS_DIR}"
    PRIVATE_INCLUDES src
)

serena_add_package(libsc DIR src/arch/m68k
    FILES
        abs.s
        atomic.s
        bit.s
        ckd_int.s
        ckd_llong.s
        div.s
        llabs.s
        memcpy.s
        memmove.s
        memset.s
        rc.s
        strcat.s
        strcat_x.s
        strchr.s
        strcmp.s
        strcpy.s
        strcpy_x.s
        strlen.s
        syscall.s
        u32toa10.s
        udiv.s
)
serena_add_package(libsc DIR src/arch/m68k-vbcc
    FILES
        __divsint64_020.s
        __divuint64_020.s
        __lshint64.s
        __modsint64_020.s
        __moduint64_020.s
        __mulint64.s
        __rshsint64.s
        __rshuint64.s
        __uint64toflt64.s
        __sint64toflt64.s
        __flt64touint64.s
        __flt64tosint64.s
)
serena_add_package(libsc DIR src/ext
    INCLUDES "${LIBM_HEADERS_DIR}"
    FILES
        _divmod64.c
        __ckd_op.c
        ckd_int.c
        ckd_llong.c
        ckd_long.c
        deque.c
        hash.c
        log2_ul.c
        log2_ull.c
        nanotime.c
        pow2_ul.c
        pow2_ull.c
        queue.c
        __fmt.c
        __utf8.c
)
serena_add_package(libsc DIR src/malloc
    FILES
        __lsta.c
)
serena_add_package(libsc DIR src/stdlib
    FILES
        abs.c
        bsearch.c
        div.c
        lldiv.c
        udiv.c
        qsort.c
        ulldiv.c
        __digits.c
        __i32toa.c
        __i64toa.c
        __strtoi32.c
        __strtoi64.c
        __strtou32.c
        __strtou64.c
        __u32toa.c
        __u64toa.c
)
serena_add_package(libsc DIR src/string
    FILES
        ctype.c
        memchr.c
        memcmp.c
        memcpy.c
        memmove.c
        memset.c
        strcat.c
        strncat_x.c
        strchr.c
        strcmp.c
        strcpy.c
        strlen.c
        strncat.c
        strncmp.c
        strncpy.c
        strncpy_x.c
        strnlen.c
        strnlen_s.c
        strrchr.c
        strstr.c
)
