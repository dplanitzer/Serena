//
//  __ckdint.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef ___CKDINT_H
#define ___CKDINT_H 1

#include <ext/ckdint.h>
#include <limits.h>

// Portable implementations of the typed checked arithmetic functions. The
// overflow is detected before the operation so that no signed overflow (which
// is undefined behavior) happens. The wrapped result is computed with unsigned
// arithmetic which wraps around by definition. Converting it back to the
// signed type gives the two's complement value on all relevant compilers.

// T: signed type, UT: the corresponding unsigned type, MIN, MAX: limits of T
#define __CKD_SIGNED_ADD(name, T, UT, MIN, MAX) \
bool name(T* _Nonnull result, T a, T b) \
{ \
    *result = (T)((UT)a + (UT)b); \
    return (b > 0) ? (a > MAX - b) : (a < MIN - b); \
}

#define __CKD_SIGNED_SUB(name, T, UT, MIN, MAX) \
bool name(T* _Nonnull result, T a, T b) \
{ \
    *result = (T)((UT)a - (UT)b); \
    return (b < 0) ? (a > MAX + b) : (a < MIN + b); \
}

#define __CKD_SIGNED_MUL(name, T, UT, MIN, MAX) \
bool name(T* _Nonnull result, T a, T b) \
{ \
    bool ovf; \
\
    if (a > 0) { \
        ovf = (b > 0) ? (a > MAX / b) : (b < MIN / a); \
    } \
    else if (a < 0) { \
        ovf = (b > 0) ? (a < MIN / b) : (b != 0 && b < MAX / a); \
    } \
    else { \
        ovf = false; \
    } \
    *result = (T)((UT)a * (UT)b); \
    return ovf; \
}

// UT: unsigned type, MAX: its maximum value
#define __CKD_UNSIGNED_ADD(name, UT) \
bool name(UT* _Nonnull result, UT a, UT b) \
{ \
    *result = a + b; \
    return (*result < a); \
}

#define __CKD_UNSIGNED_SUB(name, UT) \
bool name(UT* _Nonnull result, UT a, UT b) \
{ \
    *result = a - b; \
    return (a < b); \
}

#define __CKD_UNSIGNED_MUL(name, UT, MAX) \
bool name(UT* _Nonnull result, UT a, UT b) \
{ \
    *result = a * b; \
    return (a != 0 && b > MAX / a); \
}

#endif /* ___CKDINT_H */
