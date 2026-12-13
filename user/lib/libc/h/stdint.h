//
//  stdint.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDINT_H
#define _STDINT_H 1

#include <_dmdef.h>
#include <_wchar_minmax.h>

#define INT8_WIDTH 8
#define INT16_WIDTH 16
#define INT32_WIDTH 32
#define INT64_WIDTH 64

#define INT_FAST8_WIDTH 16
#define INT_FAST16_WIDTH 16
#define INT_FAST32_WIDTH 32
#define INT_FAST64_WIDTH 64

#define INT_LEAST8_WIDTH 8
#define INT_LEAST16_WIDTH 16
#define INT_LEAST32_WIDTH 32
#define INT_LEAST64_WIDTH 64

#define INTMAX_WIDTH __INTMAX_WIDTH
#define INTPTR_WIDTH __INTPTR_WIDTH


#define INT8_MIN  (-INT8_MAX - 1)
#define INT16_MIN (-INT16_MAX - 1)
#define INT32_MIN (-INT32_MAX - 1)
#define INT64_MIN (-INT64_MAX - 1)

#define INT_FAST8_MIN INT16_MIN
#define INT_FAST16_MIN INT16_MIN
#define INT_FAST32_MIN INT32_MIN
#define INT_FAST64_MIN INT64_MIN

#define INT_LEAST8_MIN INT8_MIN
#define INT_LEAST16_MIN INT16_MIN
#define INT_LEAST32_MIN INT32_MIN
#define INT_LEAST64_MIN INT64_MIN

#define INTMAX_MIN __INTMAX_MIN
#define INTPTR_MIN __INTPTR_MIN


#define INT8_MAX 0x7f
#define INT16_MAX 0x7fff
#define INT32_MAX 0x7fffffff
#define INT64_MAX 0x7fffffffffffffffll

#define INT_FAST8_MAX INT16_MAX
#define INT_FAST16_MAX INT16_MAX
#define INT_FAST32_MAX INT32_MAX
#define INT_FAST64_MAX INT64_MAX

#define INT_LEAST8_MAX INT8_MAX
#define INT_LEAST16_MAX INT16_MAX
#define INT_LEAST32_MAX INT32_MAX
#define INT_LEAST64_MAX INT64_MAX

#define INTMAX_MAX __INTMAX_MAX
#define INTPTR_MAX __INTPTR_MAX


#define UINT8_WIDTH 8
#define UINT16_WIDTH 16
#define UINT32_WIDTH 32
#define UINT64_WIDTH 64

#define UINT_FAST8_WIDTH 16
#define UINT_FAST16_WIDTH 16
#define UINT_FAST32_WIDTH 32
#define UINT_FAST64_WIDTH 64

#define UINT_LEAST8_WIDTH 8
#define UINT_LEAST16_WIDTH 16
#define UINT_LEAST32_WIDTH 32
#define UINT_LEAST64_WIDTH 64

#define UINTMAX_WIDTH __UINTMAX_WIDTH
#define UINTPTR_WIDTH __UINTPTR_WIDTH


#define UINT8_MAX 255
#define UINT16_MAX 65535
#define UINT32_MAX 4294967295u
#define UINT64_MAX 18446744073709551615ull

#define UINT_FAST8_MAX UINT16_MAX
#define UINT_FAST16_MAX UINT16_MAX
#define UINT_FAST32_MAX UINT32_MAX
#define UINT_FAST64_MAX UINT64_MAX

#define UINT_LEAST8_MAX UINT8_MAX
#define UINT_LEAST16_MAX UINT16_MAX
#define UINT_LEAST32_MAX UINT32_MAX
#define UINT_LEAST64_MAX UINT64_MAX

#define UINTMAX_MAX __UINTMAX_MAX
#define UINTPTR_MAX __UINTPTR_MAX


// Limits of other integer types (C99 7.18.3)
#define PTRDIFF_WIDTH __PTRDIFF_WIDTH
#define PTRDIFF_MIN __PTRDIFF_MIN
#define PTRDIFF_MAX __PTRDIFF_MAX

#define SIZE_WIDTH __SIZE_WIDTH
#define SIZE_MAX __SIZE_MAX

// sig_atomic_t is an int
#define SIG_ATOMIC_WIDTH __INT_WIDTH
#define SIG_ATOMIC_MIN __INT_MIN
#define SIG_ATOMIC_MAX __INT_MAX

// wchar_t is an unsigned int (see _wchar.h). WCHAR_MIN and WCHAR_MAX are
// defined in _wchar_minmax.h
#define WCHAR_WIDTH __UINT_WIDTH

// wint_t is an int (see wchar.h)
#define WINT_WIDTH __INT_WIDTH
#define WINT_MIN __INT_MIN
#define WINT_MAX __INT_MAX


// These macros must expand to integer constants that are usable in #if
// directives. Thus they append a suffix instead of using a cast.
#define INT8_C(val) val
#define INT16_C(val) val
#define INT32_C(val) val
#define INT64_C(val) val ## ll

#define UINT8_C(val) val
#define UINT16_C(val) val
#define UINT32_C(val) val ## u
#define UINT64_C(val) val ## ull

#if defined(__LP64__)
// intmax_t is a long in the LP64 data model
#define INTMAX_C(val) val ## l
#define UINTMAX_C(val) val ## ul
#else
#define INTMAX_C(val) val ## ll
#define UINTMAX_C(val) val ## ull
#endif


typedef signed char         int8_t;
typedef signed short        int16_t;
typedef signed int          int32_t;
typedef signed long long    int64_t;

typedef signed short        int_fast8_t;
typedef signed short        int_fast16_t;
typedef signed int          int_fast32_t;
typedef signed long long    int_fast64_t;

typedef signed char         int_least8_t;
typedef signed short        int_least16_t;
typedef signed int          int_least32_t;
typedef signed long long    int_least64_t;


typedef __intmax_t intmax_t;
typedef __intptr_t intptr_t;


typedef unsigned char       uint8_t;
typedef unsigned short      uint16_t;
typedef unsigned int        uint32_t;
typedef unsigned long long  uint64_t;

typedef unsigned short      uint_fast8_t;
typedef unsigned short      uint_fast16_t;
typedef unsigned int        uint_fast32_t;
typedef unsigned long long  uint_fast64_t;

typedef unsigned char       uint_least8_t;
typedef unsigned short      uint_least16_t;
typedef unsigned int        uint_least32_t;
typedef unsigned long long  uint_least64_t;


typedef __uintmax_t uintmax_t;
typedef __uintptr_t uintptr_t;

#endif /* _STDINT_H */
