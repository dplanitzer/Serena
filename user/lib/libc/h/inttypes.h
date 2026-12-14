//
//  inttypes.h
//  libc
//
//  Created by Dietmar Planitzer on 8/29/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _INTTYPES_H
#define _INTTYPES_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_imaxabsdiv.h>
#include <stdint.h>

__CPP_BEGIN

#define PRId8 "hhd"
#define PRId16 "hd"
#define PRId32 "d"
#define PRId64 "lld"

#define PRIi8 PRId8
#define PRIi16 PRId16
#define PRIi32 PRId32
#define PRIi64 PRId64

#define PRIu8 "hhu"
#define PRIu16 "hu"
#define PRIu32 "u"
#define PRIu64 "llu"

#define PRIo8 "hho"
#define PRIo16 "ho"
#define PRIo32 "o"
#define PRIo64 "llo"

#define PRIx8 "hhx"
#define PRIx16 "hx"
#define PRIx32 "x"
#define PRIx64 "llx"

#define PRIX8 "hhX"
#define PRIX16 "hX"
#define PRIX32 "X"
#define PRIX64 "llX"


// int_leastN_t: signed char, short, int, long long
#define PRIdLEAST8 "hhd"
#define PRIdLEAST16 "hd"
#define PRIdLEAST32 "d"
#define PRIdLEAST64 "lld"

#define PRIiLEAST8 PRIdLEAST8
#define PRIiLEAST16 PRIdLEAST16
#define PRIiLEAST32 PRIdLEAST32
#define PRIiLEAST64 PRIdLEAST64

#define PRIuLEAST8 "hhu"
#define PRIuLEAST16 "hu"
#define PRIuLEAST32 "u"
#define PRIuLEAST64 "llu"

#define PRIoLEAST8 "hho"
#define PRIoLEAST16 "ho"
#define PRIoLEAST32 "o"
#define PRIoLEAST64 "llo"

#define PRIxLEAST8 "hhx"
#define PRIxLEAST16 "hx"
#define PRIxLEAST32 "x"
#define PRIxLEAST64 "llx"

#define PRIXLEAST8 "hhX"
#define PRIXLEAST16 "hX"
#define PRIXLEAST32 "X"
#define PRIXLEAST64 "llX"


// int_fastN_t: short, short, int, long long
#define PRIdFAST8 "hd"
#define PRIdFAST16 "hd"
#define PRIdFAST32 "d"
#define PRIdFAST64 "lld"

#define PRIiFAST8 PRIdFAST8
#define PRIiFAST16 PRIdFAST16
#define PRIiFAST32 PRIdFAST32
#define PRIiFAST64 PRIdFAST64

#define PRIuFAST8 "hu"
#define PRIuFAST16 "hu"
#define PRIuFAST32 "u"
#define PRIuFAST64 "llu"

#define PRIoFAST8 "ho"
#define PRIoFAST16 "ho"
#define PRIoFAST32 "o"
#define PRIoFAST64 "llo"

#define PRIxFAST8 "hx"
#define PRIxFAST16 "hx"
#define PRIxFAST32 "x"
#define PRIxFAST64 "llx"

#define PRIXFAST8 "hX"
#define PRIXFAST16 "hX"
#define PRIXFAST32 "X"
#define PRIXFAST64 "llX"


// intmax_t is a long in the LP64 data model and a long long otherwise
#if defined(__LP64__)
#define PRIdMAX "ld"
#define PRIiMAX "ld"
#define PRIuMAX "lu"
#define PRIoMAX "lo"
#define PRIxMAX "lx"
#define PRIXMAX "lX"
#else
#define PRIdMAX "lld"
#define PRIiMAX "lld"
#define PRIuMAX "llu"
#define PRIoMAX "llo"
#define PRIxMAX "llx"
#define PRIXMAX "llX"
#endif


// intptr_t is a long long in the LLP64 data model and a long otherwise
#if defined(__LLP64__)
#define PRIdPTR "lld"
#define PRIiPTR "lld"
#define PRIuPTR "llu"
#define PRIoPTR "llo"
#define PRIxPTR "llx"
#define PRIXPTR "llX"
#else
#define PRIdPTR "ld"
#define PRIiPTR "ld"
#define PRIuPTR "lu"
#define PRIoPTR "lo"
#define PRIxPTR "lx"
#define PRIXPTR "lX"
#endif


#define SCNd8 "hhd"
#define SCNd16 "hd"
#define SCNd32 "d"
#define SCNd64 "lld"

#define SCNi8 SCNd8
#define SCNi16 SCNd16
#define SCNi32 SCNd32
#define SCNi64 SCNd64

#define SCNu8 "hhu"
#define SCNu16 "hu"
#define SCNu32 "u"
#define SCNu64 "llu"

#define SCNo8 "hho"
#define SCNo16 "ho"
#define SCNo32 "o"
#define SCNo64 "llo"

#define SCNx8 "hhx"
#define SCNx16 "hx"
#define SCNx32 "x"
#define SCNx64 "llx"


// int_leastN_t: signed char, short, int, long long
#define SCNdLEAST8 "hhd"
#define SCNdLEAST16 "hd"
#define SCNdLEAST32 "d"
#define SCNdLEAST64 "lld"

#define SCNiLEAST8 SCNdLEAST8
#define SCNiLEAST16 SCNdLEAST16
#define SCNiLEAST32 SCNdLEAST32
#define SCNiLEAST64 SCNdLEAST64

#define SCNuLEAST8 "hhu"
#define SCNuLEAST16 "hu"
#define SCNuLEAST32 "u"
#define SCNuLEAST64 "llu"

#define SCNoLEAST8 "hho"
#define SCNoLEAST16 "ho"
#define SCNoLEAST32 "o"
#define SCNoLEAST64 "llo"

#define SCNxLEAST8 "hhx"
#define SCNxLEAST16 "hx"
#define SCNxLEAST32 "x"
#define SCNxLEAST64 "llx"


// int_fastN_t: short, short, int, long long
#define SCNdFAST8 "hd"
#define SCNdFAST16 "hd"
#define SCNdFAST32 "d"
#define SCNdFAST64 "lld"

#define SCNiFAST8 SCNdFAST8
#define SCNiFAST16 SCNdFAST16
#define SCNiFAST32 SCNdFAST32
#define SCNiFAST64 SCNdFAST64

#define SCNuFAST8 "hu"
#define SCNuFAST16 "hu"
#define SCNuFAST32 "u"
#define SCNuFAST64 "llu"

#define SCNoFAST8 "ho"
#define SCNoFAST16 "ho"
#define SCNoFAST32 "o"
#define SCNoFAST64 "llo"

#define SCNxFAST8 "hx"
#define SCNxFAST16 "hx"
#define SCNxFAST32 "x"
#define SCNxFAST64 "llx"


// intmax_t is a long in the LP64 data model and a long long otherwise
#if defined(__LP64__)
#define SCNdMAX "ld"
#define SCNiMAX "ld"
#define SCNuMAX "lu"
#define SCNoMAX "lo"
#define SCNxMAX "lx"
#define SCNXMAX "lX"
#else
#define SCNdMAX "lld"
#define SCNiMAX "lld"
#define SCNuMAX "llu"
#define SCNoMAX "llo"
#define SCNxMAX "llx"
#define SCNXMAX "llX"
#endif


// intptr_t is a long long in the LLP64 data model and a long otherwise
#if defined(__LLP64__)
#define SCNdPTR "lld"
#define SCNiPTR "lld"
#define SCNuPTR "llu"
#define SCNoPTR "llo"
#define SCNxPTR "llx"
#define SCNXPTR "llX"
#else
#define SCNdPTR "ld"
#define SCNiPTR "ld"
#define SCNuPTR "lu"
#define SCNoPTR "lo"
#define SCNxPTR "lx"
#define SCNXPTR "lX"
#endif

extern intmax_t strtoimax(const char * _Restrict str, char ** _Restrict str_end, int base);
extern uintmax_t strtoumax(const char * _Restrict str, char ** _Restrict str_end, int base);

// __wchar32_t is wchar_t. inttypes.h doesn't define the name wchar_t (C99 7.8)
extern intmax_t wcstoimax(const __wchar32_t * _Nonnull _Restrict nptr, __wchar32_t * _Nonnull * _Nullable _Restrict endptr, int base);
extern uintmax_t wcstoumax(const __wchar32_t * _Nonnull _Restrict nptr, __wchar32_t * _Nonnull * _Nullable _Restrict endptr, int base);

__CPP_END

#endif /* _INTTYPES_H */
