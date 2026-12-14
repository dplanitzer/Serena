//
//  wchar.h
//  libc
//
//  Created by Dietmar Planitzer on 12/7/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _WCHAR_H
#define _WCHAR_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_dmdef.h>
#include <_null.h>
#include <_size.h>
#include <_wchar.h>
#include <_mbstate.h>
#include <_wchar_minmax.h>
#include <_wint.h>
#include <_va_list.h>

__CPP_BEGIN

#ifndef _MBSTATE_T_DEFINED
#define _MBSTATE_T_DEFINED 1
typedef __mbstate_t mbstate_t;
#endif

// Incomplete types. Defined in time.h and stdio.h
struct tm;
struct __FILE;



// Multibyte/wide character conversion (C99 7.24.6). The multibyte encoding is
// UTF-8 and a wchar_t holds a UTF-32 code point. A NULL mbstate_t pointer
// selects an internal state that is private to each function.
extern wint_t btowc(int c);
extern int wctob(wint_t c);

extern int mbsinit(const mbstate_t * _Nullable ps);

extern size_t mbrlen(const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps);
extern size_t mbrtowc(wchar_t * _Nullable _Restrict pwc, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps);
extern size_t wcrtomb(char * _Nullable _Restrict s, wchar_t wc, mbstate_t * _Nullable _Restrict ps);

extern size_t mbsrtowcs(wchar_t * _Nullable _Restrict dst, const char * _Nullable * _Nonnull _Restrict src, size_t len, mbstate_t * _Nullable _Restrict ps);
extern size_t wcsrtombs(char * _Nullable _Restrict dst, const wchar_t * _Nullable * _Nonnull _Restrict src, size_t len, mbstate_t * _Nullable _Restrict ps);


// Wide string functions (C99 7.24.4.2 - 7.24.4.6)
extern size_t wcslen(const wchar_t * _Nonnull s);

extern wchar_t * _Nonnull wcscpy(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2);
extern wchar_t * _Nonnull wcsncpy(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n);

extern wchar_t * _Nonnull wcscat(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2);
extern wchar_t * _Nonnull wcsncat(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n);

extern int wcscmp(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2);
extern int wcsncmp(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2, size_t n);
extern int wcscoll(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2);
extern size_t wcsxfrm(wchar_t * _Nullable _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n);

extern wchar_t * _Nullable wcschr(const wchar_t * _Nonnull s, wchar_t c);
extern wchar_t * _Nullable wcsrchr(const wchar_t * _Nonnull s, wchar_t c);
extern size_t wcsspn(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2);
extern size_t wcscspn(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2);
extern wchar_t * _Nullable wcspbrk(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2);
extern wchar_t * _Nullable wcsstr(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2);
extern wchar_t * _Nullable wcstok(wchar_t * _Nullable _Restrict s1, const wchar_t * _Nonnull _Restrict s2, wchar_t * _Nullable * _Nonnull _Restrict ptr);

extern wchar_t * _Nullable wmemchr(const wchar_t * _Nonnull s, wchar_t c, size_t n);
extern int wmemcmp(const wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2, size_t n);
extern wchar_t * _Nonnull wmemcpy(wchar_t * _Nonnull _Restrict s1, const wchar_t * _Nonnull _Restrict s2, size_t n);
extern wchar_t * _Nonnull wmemmove(wchar_t * _Nonnull s1, const wchar_t * _Nonnull s2, size_t n);
extern wchar_t * _Nonnull wmemset(wchar_t * _Nonnull s, wchar_t c, size_t n);


// Wide string numeric conversion (C99 7.24.4.1)
extern double wcstod(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr);
extern float wcstof(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr);
extern long double wcstold(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr);

extern long wcstol(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr, int base);
extern long long wcstoll(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr, int base);
extern unsigned long wcstoul(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr, int base);
extern unsigned long long wcstoull(const wchar_t * _Nonnull _Restrict nptr, wchar_t * _Nonnull * _Nullable _Restrict endptr, int base);

// Wide character time conversion (C99 7.24.5)
extern size_t wcsftime(wchar_t * _Nonnull _Restrict s, size_t maxsize, const wchar_t * _Nonnull _Restrict format, const struct tm * _Nonnull _Restrict timeptr);


// Wide character I/O (C99 7.24.3). A stream is either byte or wide oriented.
// The stream data of a wide oriented stream is UTF-8.
extern wint_t fgetwc(struct __FILE * _Nonnull s);
extern wint_t getwc(struct __FILE * _Nonnull s);
extern wint_t getwchar(void);
extern wchar_t * _Nullable fgetws(wchar_t * _Nonnull _Restrict ws, int n, struct __FILE * _Nonnull _Restrict s);

extern wint_t fputwc(wchar_t c, struct __FILE * _Nonnull s);
extern wint_t putwc(wchar_t c, struct __FILE * _Nonnull s);
extern wint_t putwchar(wchar_t c);
extern int fputws(const wchar_t * _Nonnull _Restrict ws, struct __FILE * _Nonnull _Restrict s);

extern wint_t ungetwc(wint_t c, struct __FILE * _Nonnull s);
extern int fwide(struct __FILE * _Nonnull s, int mode);


// Formatted wide character I/O (C99 7.24.2). The field width and precision of
// %c, %s, %lc and %ls in the wprintf functions count wide characters.
extern int fwprintf(struct __FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, ...);
extern int wprintf(const wchar_t * _Nonnull _Restrict format, ...);
extern int swprintf(wchar_t * _Nonnull _Restrict ws, size_t n, const wchar_t * _Nonnull _Restrict format, ...);
extern int vfwprintf(struct __FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, __va_list ap);
extern int vwprintf(const wchar_t * _Nonnull _Restrict format, __va_list ap);
extern int vswprintf(wchar_t * _Nonnull _Restrict ws, size_t n, const wchar_t * _Nonnull _Restrict format, __va_list ap);

extern int fwscanf(struct __FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, ...);
extern int wscanf(const wchar_t * _Nonnull _Restrict format, ...);
extern int swscanf(const wchar_t * _Nonnull _Restrict ws, const wchar_t * _Nonnull _Restrict format, ...);
extern int vfwscanf(struct __FILE * _Nonnull _Restrict s, const wchar_t * _Nonnull _Restrict format, __va_list ap);
extern int vwscanf(const wchar_t * _Nonnull _Restrict format, __va_list ap);
extern int vswscanf(const wchar_t * _Nonnull _Restrict ws, const wchar_t * _Nonnull _Restrict format, __va_list ap);

__CPP_END

#endif /* _WCHAR_H */
