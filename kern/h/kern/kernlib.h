//
//  kern/kernlib.h
//  kernel
//
//  Created by Dietmar Planitzer on 5/12/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _KERN_KERNLIB_H
#define _KERN_KERNLIB_H 1

#include <_cmndef.h>
#include <_absdiv.h>
#include <_imaxabsdiv.h>
#include <_offsetof.h>
#include <_sortsearch.h>
#include <_ssize.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdnoreturn.h>
#include <ext/limits.h>
#include <ext/math.h>
#include <kern/errno.h>
#include <kpi/_access.h>
#include <kpi/_seek.h>

__CPP_BEGIN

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


_Noreturn extern void fatal(const char* _Nonnull format, ...);
_Noreturn extern void vfatal(const char* _Nonnull format, va_list ap);
_Noreturn extern void fatalError(const char* _Nonnull filename, int line, int err);
_Noreturn extern void fatalAbort(const char* _Nonnull funcname, int line);
_Noreturn extern void _fatalException(void* _Nonnull ksp);

#define abort() fatalAbort(__func__, __LINE__)


// Converts 'val' to a NUL terminated string in 'buf'. 'radix' must be 2, 8, 10
// or 16. Radix 10 produces a signed representation, the other radixes an unsigned
// one. 'buf' must be at least DIGIT_BUFFER_CAPACITY bytes big. Returns 'buf' on
// success and NULL if 'radix' is not supported.
extern char * _Nullable itoa(int val, char * _Nonnull buf, int radix);

// 'bufSize' is max string length + 1. All of 'src' has to fit in 'bufSize'.
// Returns EOK on success; EINVAL if 'bufSize' < 1 and ERANGE if 'src' doesn't
// fit in 'buf'.
extern errno_t strtobuf(char* _Nonnull buf, size_t bufSize, const char* _Nonnull src);


// Recommended size of a buffer for a digit string produced by itoa(). Big enough
// for the longest possible digit string of a 64bit integer value: sign byte +
// longest digit sequence (64 binary digits) + NUL byte = 66 bytes (rounded up).
// itoa() itself needs at most 1 + 32 + 1 = 34 bytes.
#define DIGIT_BUFFER_CAPACITY 67

__CPP_END

#endif /* _KERN_KERNLIB_H */
