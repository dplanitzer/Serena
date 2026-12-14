//
//  stdlib.h
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDLIB_H
#define _STDLIB_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_absdiv.h>
#include <_sortsearch.h>
#include <_noreturn.h>
#include <_null.h>
#include <_size.h>
#include <_wchar.h>
#include <malloc.h>

__CPP_BEGIN

_Noreturn extern void abort(void);


#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1


// Maximum number of bytes in a multibyte character in the current locale. The
// "C" locale uses UTF-8 as the multibyte encoding, which needs at most 4 bytes
// per Unicode code point. A wchar_t holds the same code point as a UTF-32 value.
// Must not be greater than MB_LEN_MAX.
#define MB_CUR_MAX ((size_t)4)


extern int atexit(void (* _Nonnull func)(void));
_Noreturn extern void exit(int status);
_Noreturn extern void _Exit(int status);


extern double atof(const char * _Nonnull str);
extern int atoi(const char * _Nonnull str);
extern long atol(const char * _Nonnull str);
extern long long atoll(const char * _Nonnull str);

extern long strtol(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end, int base);
extern long long strtoll(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end, int base);

extern unsigned long strtoul(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end, int base);
extern unsigned long long strtoull(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end, int base);

extern float strtof(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end);
extern double strtod(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end);
extern long double strtold(const char * _Nonnull _Restrict str, char * _Nonnull * _Nullable _Restrict str_end);


#define RAND_MAX 0x7fffffff

extern void srand(unsigned int seed);
extern int rand(void);
#ifdef _POSIX_SOURCE
extern int rand_r(unsigned int * _Nonnull seed);
#endif


extern char * _Nullable getenv(const char * _Nonnull name);

#ifdef _POSIX_SOURCE
extern int setenv(const char * _Nonnull name, const char * _Nonnull value, int overwrite);
extern int unsetenv(const char * _Nonnull name);

// These enviornment related APIs are broken by design. Their use is strongly
// discouraged and code which uses these functions should be updated to use the
// environment related functions listed above.
extern char * _Nullable * _Nonnull environ;
extern int putenv(char * _Nonnull str);
#endif

extern int system(const char * _Nullable string);


// Multibyte/wide character conversion (C99 7.20.7, 7.20.8). The multibyte
// encoding is UTF-8 and a wchar_t holds a UTF-32 code point. UTF-8 isn't a
// state-dependent encoding.
extern int mblen(const char * _Nullable s, size_t n);
extern int mbtowc(wchar_t * _Nullable _Restrict pwc, const char * _Nullable _Restrict s, size_t n);
extern int wctomb(char * _Nullable s, wchar_t wc);

extern size_t mbstowcs(wchar_t * _Nullable _Restrict pwcs, const char * _Nonnull _Restrict s, size_t n);
extern size_t wcstombs(char * _Nullable _Restrict s, const wchar_t * _Nonnull _Restrict pwcs, size_t n);

__CPP_END

#endif /* _STDLIB_H */
