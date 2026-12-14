//
//  _dmdef.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/31/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef __DMDEF_H
#define __DMDEF_H 1

#if defined(__M68K__)
#define __ILP32__ 1
#elif defined(_WIN64)
#define __LLP64__ 1
#elif defined(__LP64__) || defined(_LP64)
#ifndef __LP64__
#define __LP64__ 1
#endif
#elif defined(_M_IX86) || defined(__i386__)
#define __ILP32__ 1
#else
#error "Unknown platform"
#endif


#define __CHAR_WIDTH 8
#define __CHAR_MAX_BASE_10_DIGITS 3

#define __SHORT_WIDTH 16
#define __SHORT_MAX_BASE_10_DIGITS 5


// A wchar_t holds a UTF-32 character in all data models. Headers that must not
// expose wchar_t (e.g. inttypes.h) use __wchar32_t
typedef unsigned int __wchar32_t;


// Supported data models:
// ILP32 (4/4/4): int, long and pointers are 32bit wide
// LP64  (4/8/8): int is 32bit wide, long and pointers are 64bit wide
// LLP64 (4/4/8): int and long are 32bit; pointers are 64bit wide
// See: <https://en.cppreference.com/w/c/language/arithmetic_types>
//
// This header auto-selects the data model based on CPU specific pre-processor
// symbols defined by the C/C++ compiler used to compile this file:
// __ILP32__    (Serena, POSIX and Windows style 32bit address space)
// __LP64__     (Serena & POSIX style 64bit address space)
// __LLP64__    (Windows style 64bit address space)
#ifdef __ILP32__
//
// ILP32
//

#define __INT_WIDTH 32
#define __INT_MIN (-__INT_MAX - 1)
#define __INT_MAX 0x7fffffff
#define __INT_MAX_BASE_10_DIGITS 10

#define __UINT_WIDTH 32
#define __UINT_MAX 4294967295u

#define __LONG_WIDTH 32
#define __LONG_MIN (-__LONG_MAX - 1)
#define __LONG_MAX 0x7fffffffl
#define __LONG_MAX_BASE_10_DIGITS 10

#define __ULONG_WIDTH 32
#define __ULONG_MAX 4294967295ul

#define __LLONG_WIDTH 64
#define __LLONG_MIN (-__LLONG_MAX - 1)
#define __LLONG_MAX 0x7fffffffffffffffll
#define __LLONG_MAX_BASE_10_DIGITS 19

#define __ULLONG_WIDTH 64
#define __ULLONG_MAX 18446744073709551615ull


// intmax_t
typedef long long __intmax_t;

#define __INTMAX_WIDTH 64
#define __INTMAX_MIN (-__INTMAX_MAX - 1)
#define __INTMAX_MAX 0x7fffffffffffffffll
#define __INTMAX_MAX_BASE_10_DIGITS 19


// uintmax_t
typedef unsigned long long __uintmax_t;

#define __UINTMAX_WIDTH 64
#define __UINTMAX_MAX 18446744073709551615ull
#define __UINTMAX_MAX_BASE_10_DIGITS 19


// intptr_t
typedef long __intptr_t;

#define __INTPTR_WIDTH 32
#define __INTPTR_MIN (-__INTPTR_MAX - 1)
#define __INTPTR_MAX 0x7fffffffl


// uintptr_t
typedef unsigned long __uintptr_t;

#define __UINTPTR_WIDTH 32
#define __UINTPTR_MAX 4294967295ul


// ptrdiff_t
typedef long __ptrdiff_t;

#define __PTRDIFF_WIDTH 32
#define __PTRDIFF_MIN (-__PTRDIFF_MAX - 1)
#define __PTRDIFF_MAX 0x7fffffffl


// size_t
typedef unsigned long __size_t;

#define __SIZE_WIDTH 32
#define __SIZE_MAX 4294967295ul


// ssize_t
typedef long __ssize_t;

#define __SSIZE_WIDTH 32
#define __SSIZE_MIN (-__SSIZE_MAX - 1)
#define __SSIZE_MAX 0x7fffffffl


// off_t
typedef long long __off_t;

#define __OFF_WIDTH 64
#define __OFF_MIN (-__OFF_MAX - 1)
#define __OFF_MAX 0x7fffffffffffffffll

#elif __LP64__
//
// LP64
//

#define __INT_WIDTH 32
#define __INT_MIN (-__INT_MAX - 1)
#define __INT_MAX 0x7fffffff
#define __INT_MAX_BASE_10_DIGITS 10

#define __UINT_WIDTH 32
#define __UINT_MAX 4294967295u

#define __LONG_WIDTH 64
#define __LONG_MIN (-__LONG_MAX - 1)
#define __LONG_MAX 0x7fffffffffffffffl
#define __LONG_MAX_BASE_10_DIGITS 19

#define __ULONG_WIDTH 64
#define __ULONG_MAX 18446744073709551615ul

#define __LLONG_WIDTH 64
#define __LLONG_MIN (-__LLONG_MAX - 1)
#define __LLONG_MAX 0x7fffffffffffffffll
#define __LLONG_MAX_BASE_10_DIGITS 19

#define __ULLONG_WIDTH 64
#define __ULLONG_MAX 18446744073709551615ull


// intmax_t
typedef long __intmax_t;

#define __INTMAX_WIDTH 64
#define __INTMAX_MIN (-__INTMAX_MAX - 1)
#define __INTMAX_MAX 0x7fffffffffffffffl
#define __INTMAX_MAX_BASE_10_DIGITS 19


// uintmax_t
typedef unsigned long __uintmax_t;

#define __UINTMAX_WIDTH 64
#define __UINTMAX_MAX 18446744073709551615ul
#define __UINTMAX_MAX_BASE_10_DIGITS 19


// intptr_t
typedef long __intptr_t;

#define __INTPTR_WIDTH 64
#define __INTPTR_MIN (-__INTPTR_MAX - 1)
#define __INTPTR_MAX 0x7fffffffffffffffl


// uintptr_t
typedef unsigned long __uintptr_t;

#define __UINTPTR_WIDTH 64
#define __UINTPTR_MAX 18446744073709551615ul


// ptrdiff_t
typedef long __ptrdiff_t;

#define __PTRDIFF_WIDTH 64
#define __PTRDIFF_MIN (-__PTRDIFF_MAX - 1)
#define __PTRDIFF_MAX 0x7fffffffffffffffl


// size_t
typedef unsigned long __size_t;

#define __SIZE_WIDTH 64
#define __SIZE_MAX 18446744073709551615ul


// ssize_t
typedef long __ssize_t;

#define __SSIZE_WIDTH 64
#define __SSIZE_MIN (-__SSIZE_MAX - 1)
#define __SSIZE_MAX 0x7fffffffffffffffl


// off_t
typedef long long __off_t;

#define __OFF_WIDTH 64
#define __OFF_MIN (-__OFF_MAX - 1)
#define __OFF_MAX 0x7fffffffffffffffll

#elif __LLP64__
//
// LLP64
//

#define __INT_WIDTH 32
#define __INT_MIN (-__INT_MAX - 1)
#define __INT_MAX 0x7fffffff
#define __INT_MAX_BASE_10_DIGITS 10

#define __UINT_WIDTH 32
#define __UINT_MAX 4294967295u

#define __LONG_WIDTH 32
#define __LONG_MIN (-__LONG_MAX - 1)
#define __LONG_MAX 0x7fffffffl
#define __LONG_MAX_BASE_10_DIGITS 10

#define __ULONG_WIDTH 32
#define __ULONG_MAX 4294967295ul

#define __LLONG_WIDTH 64
#define __LLONG_MIN (-__LLONG_MAX - 1)
#define __LLONG_MAX 0x7fffffffffffffffll
#define __LLONG_MAX_BASE_10_DIGITS 19

#define __ULLONG_WIDTH 64
#define __ULLONG_MAX 18446744073709551615ull


// intmax_t
typedef long long __intmax_t;

#define __INTMAX_WIDTH 64
#define __INTMAX_MIN (-__INTMAX_MAX - 1)
#define __INTMAX_MAX 0x7fffffffffffffffll
#define __INTMAX_MAX_BASE_10_DIGITS 19


// uintmax_t
typedef unsigned long long __uintmax_t;

#define __UINTMAX_WIDTH 64
#define __UINTMAX_MAX 18446744073709551615ull
#define __UINTMAX_MAX_BASE_10_DIGITS 19


// intptr_t
typedef long long __intptr_t;

#define __INTPTR_WIDTH 64
#define __INTPTR_MIN (-__INTPTR_MAX - 1)
#define __INTPTR_MAX 0x7fffffffffffffffll


// uintptr_t
typedef unsigned long long __uintptr_t;

#define __UINTPTR_WIDTH 64
#define __UINTPTR_MAX 18446744073709551615ull


// ptrdiff_t
typedef long long __ptrdiff_t;

#define __PTRDIFF_WIDTH 64
#define __PTRDIFF_MIN (-__PTRDIFF_MAX - 1)
#define __PTRDIFF_MAX 0x7fffffffffffffffll


// size_t
typedef unsigned long long __size_t;

#define __SIZE_WIDTH 64
#define __SIZE_MAX 18446744073709551615ull


// ssize_t
typedef long long __ssize_t;

#define __SSIZE_WIDTH 64
#define __SSIZE_MIN (-__SSIZE_MAX - 1)
#define __SSIZE_MAX 0x7fffffffffffffffll


// off_t
typedef long long __off_t;

#define __OFF_WIDTH 64
#define __OFF_MIN (-__OFF_MAX - 1)
#define __OFF_MAX 0x7fffffffffffffffll

#else

#error "unknown data model"

#endif

#if __SSIZE_WIDTH != __SIZE_WIDTH
    #error("__ssize_t and __size_t must have the same bit width")
#endif

#endif /* __DMDEF_H */
