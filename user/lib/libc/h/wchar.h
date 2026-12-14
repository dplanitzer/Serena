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

__CPP_BEGIN

typedef __mbstate_t mbstate_t;

// Incomplete type. Defined in time.h
struct tm;

typedef int wint_t;

#define WEOF ((wint_t)(-1))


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

__CPP_END

#endif /* _WCHAR_H */
