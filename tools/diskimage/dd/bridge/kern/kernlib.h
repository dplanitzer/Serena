//
//  kern/kernlib.h
//  diskimage
//
//  Created by Dietmar Planitzer on 5/12/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _KERN_KERNLIB_H
#define _KERN_KERNLIB_H 1

#include <_cmndef.h>
#include <inttypes.h>   // imaxabs(), imaxdiv()
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h> // abort(), abs(), div(), qsort(), bsearch(), itoa(), ltoa(), strtol()
#include <stdnoreturn.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <kern/errno.h>
#include <kpi/_access.h>
#include <kpi/_seek.h>

__CPP_BEGIN


//
// NOTE: All kernel related code must be compiled with a pure C environment. Eg
// no POSIX extensions (since those extensions would collide with our own POSIX-
// like definitions).
//
// Windows: compile with /std:c11
//


// Convert a size_t to a ssize_t with clamping
#define __SSizeByClampingSize(ub) (ssize_t)__min(ub, SSIZE_MAX)


// Minimum size for types
// (Spelled out in a comment because C is stupid and doesn't give us a simple & easy
// way to statically compare the size of two types. Supporting that would be just
// too easy you know and the language only has had like 50 years to mature...)
// 
// uid_t        <= int
// gid_t        <= int
// errno_t      <= int
// pid_t        <= int
// fsid_t       <= int


// Size constructors
#define SIZE_GB(x)  ((unsigned long)(x) * 1024ul * 1024ul * 1024ul)
#define SIZE_MB(x)  ((unsigned long)(x) * 1024ul * 1024ul)
#define SIZE_KB(x)  ((unsigned long)(x) * 1024ul)


// Recommended size of a buffer for a digit string produced by itoa(). Big enough
// for the longest possible digit string of a 64bit integer value: sign byte +
// longest digit sequence (64 binary digits) + NUL byte = 66 bytes (rounded up).
#define DIGIT_BUFFER_CAPACITY 67

// defined in diskimage.c
_Noreturn extern void fatal(const char* _Nonnull format, ...);
_Noreturn extern void vfatal(const char* _Nonnull format, va_list ap);

// 'bufSize' is max string length + 1. All of 'src' has to fit in 'bufSize'.
// Returns EOK on success; EINVAL if 'bufSize' < 1 and ERANGE if 'src' doesn't
// fit in 'buf'.
extern errno_t strtobuf(char* _Nonnull buf, size_t bufSize, const char* _Nonnull src);

__CPP_END

#endif /* _KERN_KERNLIB_H */
