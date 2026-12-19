//
//  limits.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _LIMITS_H
#define _LIMITS_H 1

#include <_dmdef.h>
#ifdef _POSIX_SOURCE
// POSIX: PATH_MAX, NAME_MAX, etc
#include <kpi/syslimits.h>
#endif
#if defined(_POSIX_SOURCE) || defined(__SERENA__)
// POSIX: PIPE_BUF
#include <kpi/pipe.h>
#endif

#define BOOL_WIDTH  1

#define CHAR_WIDTH 8
#define CHAR_BIT 8
#define CHAR_MIN (-CHAR_MAX - 1)
#define CHAR_MAX 0x7f

#define SCHAR_WIDTH 8
#define SCHAR_MIN (-SCHAR_MAX - 1)
#define SCHAR_MAX 0x7f

#define SHRT_WIDTH 16
#define SHRT_MIN (-SHRT_MAX - 1)
#define SHRT_MAX 0x7fff

#define INT_WIDTH __INT_WIDTH
#define INT_MIN __INT_MIN
#define INT_MAX __INT_MAX

#define LONG_WIDTH __LONG_WIDTH
#define LONG_MIN __LONG_MIN
#define LONG_MAX __LONG_MAX

#define LLONG_WIDTH __LLONG_WIDTH
#define LLONG_MIN __LLONG_MIN
#define LLONG_MAX __LLONG_MAX

#define UCHAR_WIDTH 8
#define UCHAR_MAX 255

#define USHRT_WIDTH 16
#define USHRT_MAX 65535

#define UINT_WIDTH __UINT_WIDTH
#define UINT_MAX __UINT_MAX

#define ULONG_WIDTH __ULONG_WIDTH
#define ULONG_MAX __ULONG_MAX

#define ULLONG_WIDTH __ULLONG_WIDTH
#define ULLONG_MAX __ULLONG_MAX

// Assumes UTF-8 as the multibyte character encoding: a UTF-8 sequence encodes a
// Unicode code point (U+0000 - U+10FFFF) in at most 4 bytes.
#define MB_LEN_MAX 4

#ifdef _POSIX_SOURCE
#define ATEXIT_MAX 32
#endif

#endif /* _LIMITS_H */
