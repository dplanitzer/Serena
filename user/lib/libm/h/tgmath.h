//
//  tgmath.h
//  libm
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _TGMATH_H
#define _TGMATH_H 1

#include <math.h>

// Type-generic math macros (C99 7.22). A macro calls the float, double or
// long double version of a function based on the types of its generic
// arguments: long double if any of them is a long double, otherwise double if
// any of them is a double or an integer, otherwise float. Each argument is
// evaluated exactly once.
//
// The complex versions and the complex-only macros (carg, cimag, conj, cproj,
// creal) are not provided because vbcc does not support _Complex.
//
// C11 compilers use _Generic. vbcc has neither _Generic nor typeof and the type
// is determined with sizeof() instead. Adding an unsigned long long lvalue to an
// argument converts every integer type to an 8 byte type while a float stays a
// float. The lvalue is never evaluated because it only appears inside sizeof().
// (vbcc narrows a constant like 0ULL first and int + 0ULL ends up as an int.)
// The value of a call is always correct. Its type is the type of the selected
// function on vbcc because vbcc gives a ?: with a constant condition the type of
// the selected operand. A standard C compiler would give the ?: the common type
// (double) instead.
// Note that long double is the same as double on vbcc (see below).

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && !defined(__VBCC__)

#define __tg_t(x) _Generic((x), float: 0.0f, long double: 0.0L, default: 0.0)
#define __tg_sel(fn, t) _Generic((t), float: fn##f, long double: fn##l, default: fn)

#define __tg_fn1(fn, x)         __tg_sel(fn, __tg_t(x))(x)
#define __tg_fn1x(fn, x, a)     __tg_sel(fn, __tg_t(x))(x, a)
#define __tg_fn2(fn, x, y)      __tg_sel(fn, __tg_t(x) + __tg_t(y))(x, y)
#define __tg_fn2x(fn, x, y, a)  __tg_sel(fn, __tg_t(x) + __tg_t(y))(x, y, a)
#define __tg_fn3(fn, x, y, z)   __tg_sel(fn, __tg_t(x) + __tg_t(y) + __tg_t(z))(x, y, z)

#else

#define __tg_isf(x)     (sizeof((x) + *(unsigned long long*)0) == sizeof(float))

// long double is the same as double on vbcc and math.h does not declare the
// long double functions for vbcc. A long double argument selects the double
// function, which is exact.
#define __tg_fn1(fn, x) \
    (__tg_isf(x) ? fn##f(x) : fn(x))
#define __tg_fn1x(fn, x, a) \
    (__tg_isf(x) ? fn##f(x, a) : fn(x, a))
#define __tg_fn2(fn, x, y) \
    ((__tg_isf(x) && __tg_isf(y)) ? fn##f(x, y) : fn(x, y))
#define __tg_fn2x(fn, x, y, a) \
    ((__tg_isf(x) && __tg_isf(y)) ? fn##f(x, y, a) : fn(x, y, a))
#define __tg_fn3(fn, x, y, z) \
    ((__tg_isf(x) && __tg_isf(y) && __tg_isf(z)) ? fn##f(x, y, z) : fn(x, y, z))

#endif


#define acos(x)         __tg_fn1(acos, x)
#define acosh(x)        __tg_fn1(acosh, x)
#define asin(x)         __tg_fn1(asin, x)
#define asinh(x)        __tg_fn1(asinh, x)
#define atan(x)         __tg_fn1(atan, x)
#define atanh(x)        __tg_fn1(atanh, x)
#define cbrt(x)         __tg_fn1(cbrt, x)
#define ceil(x)         __tg_fn1(ceil, x)
#define cos(x)          __tg_fn1(cos, x)
#define cosh(x)         __tg_fn1(cosh, x)
#define erf(x)          __tg_fn1(erf, x)
#define erfc(x)         __tg_fn1(erfc, x)
#define exp(x)          __tg_fn1(exp, x)
#define exp2(x)         __tg_fn1(exp2, x)
#define expm1(x)        __tg_fn1(expm1, x)
#define fabs(x)         __tg_fn1(fabs, x)
#define floor(x)        __tg_fn1(floor, x)
#define ilogb(x)        __tg_fn1(ilogb, x)
#define lgamma(x)       __tg_fn1(lgamma, x)
#define llrint(x)       __tg_fn1(llrint, x)
#define llround(x)      __tg_fn1(llround, x)
#define log(x)          __tg_fn1(log, x)
#define log10(x)        __tg_fn1(log10, x)
#define log1p(x)        __tg_fn1(log1p, x)
#define log2(x)         __tg_fn1(log2, x)
#define logb(x)         __tg_fn1(logb, x)
#define lrint(x)        __tg_fn1(lrint, x)
#define lround(x)       __tg_fn1(lround, x)
#define nearbyint(x)    __tg_fn1(nearbyint, x)
#define rint(x)         __tg_fn1(rint, x)
#define round(x)        __tg_fn1(round, x)
#define sin(x)          __tg_fn1(sin, x)
#define sinh(x)         __tg_fn1(sinh, x)
#define sqrt(x)         __tg_fn1(sqrt, x)
#define tan(x)          __tg_fn1(tan, x)
#define tanh(x)         __tg_fn1(tanh, x)
#define tgamma(x)       __tg_fn1(tgamma, x)
#define trunc(x)        __tg_fn1(trunc, x)

#define atan2(x, y)     __tg_fn2(atan2, x, y)
#define copysign(x, y)  __tg_fn2(copysign, x, y)
#define fdim(x, y)      __tg_fn2(fdim, x, y)
#define fmax(x, y)      __tg_fn2(fmax, x, y)
#define fmin(x, y)      __tg_fn2(fmin, x, y)
#define fmod(x, y)      __tg_fn2(fmod, x, y)
#define hypot(x, y)     __tg_fn2(hypot, x, y)
#define nextafter(x, y) __tg_fn2(nextafter, x, y)
#define pow(x, y)       __tg_fn2(pow, x, y)
#define remainder(x, y) __tg_fn2(remainder, x, y)

#define fma(x, y, z)    __tg_fn3(fma, x, y, z)

// Only the first argument (and the second of remquo) is generic
#define frexp(x, e)     __tg_fn1x(frexp, x, e)
#define ldexp(x, e)     __tg_fn1x(ldexp, x, e)
#define scalbln(x, e)   __tg_fn1x(scalbln, x, e)
#define scalbn(x, e)    __tg_fn1x(scalbn, x, e)
#define remquo(x, y, q) __tg_fn2x(remquo, x, y, q)

// math.h does not declare nexttoward() and nexttowardf() for vbcc
#ifndef __VBCC__
#define nexttoward(x, y) __tg_fn1x(nexttoward, x, y)
#endif

#endif /* _TGMATH_H */
