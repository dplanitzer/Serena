//
//  uchar.h
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _UCHAR_H
#define _UCHAR_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_size.h>
#include <_mbstate.h>

__CPP_BEGIN

// Unicode utilities (C11 7.28, C23 7.30). The multibyte encoding is UTF-8.
// char8_t, char16_t and char32_t hold UTF-8, UTF-16 and UTF-32 code units.
#define __STDC_UTF_16__ 1
#define __STDC_UTF_32__ 1

#ifndef _MBSTATE_T_DEFINED
#define _MBSTATE_T_DEFINED 1
typedef __mbstate_t mbstate_t;
#endif

typedef unsigned char char8_t;      // C23
typedef unsigned short char16_t;    // uint_least16_t
typedef unsigned int char32_t;      // uint_least32_t

// The functions return (size_t)-3 if they store a code unit that belongs to a
// character whose input bytes were consumed by an earlier call (the low
// surrogate of a UTF-16 pair or the following UTF-8 code units). A NULL
// mbstate_t pointer selects an internal state that is private to each function.
extern size_t mbrtoc8(char8_t * _Nullable _Restrict pc8, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps);
extern size_t c8rtomb(char * _Nullable _Restrict s, char8_t c8, mbstate_t * _Nullable _Restrict ps);

extern size_t mbrtoc16(char16_t * _Nullable _Restrict pc16, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps);
extern size_t c16rtomb(char * _Nullable _Restrict s, char16_t c16, mbstate_t * _Nullable _Restrict ps);

extern size_t mbrtoc32(char32_t * _Nullable _Restrict pc32, const char * _Nullable _Restrict s, size_t n, mbstate_t * _Nullable _Restrict ps);
extern size_t c32rtomb(char * _Nullable _Restrict s, char32_t c32, mbstate_t * _Nullable _Restrict ps);

__CPP_END

#endif /* _UCHAR_H */
