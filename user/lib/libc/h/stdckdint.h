//
//  stdckdint.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDCKDINT_H
#define _STDCKDINT_H 1

#include <_cmndef.h>
#include <_dmdef.h>

__CPP_BEGIN

// Checked integer arithmetic (C23 7.20)
#define __STDC_VERSION_STDCKDINT_H__ 202311L

// bool ckd_add(type1* result, type2 a, type3 b)
// bool ckd_sub(type1* result, type2 a, type3 b)
// bool ckd_mul(type1* result, type2 a, type3 b)
// The mathematical result of 'a' op 'b' (as if computed with infinite
// precision) is stored in '*result' reduced to the width of its type (two's
// complement wrap-around). Returns true if the result doesn't fit into the type
// of '*result' (overflow) and false otherwise. The types may be any signed or
// unsigned integer types except bool, plain char and enumerations.
//
// This is C99 code: there's no _Generic and no typeof. The width of a type is
// determined with sizeof and its signedness with the conditional operator:
// (c ? (x) : 0) - 1 has the common type of int and the (promoted) type of 'x'.
// It is -1 if that type is signed and the maximum value of the type if it is
// unsigned. 'x' isn't evaluated because 'c' is 0 at runtime.
// Two vbcc bugs shape this: with a constant condition vbcc gives the result of
// ?: the type of the selected operand instead of the common type. And it
// evaluates comparisons of folded unsigned constants as if they were signed. So
// the condition and the comparison both use __ckd_zero, a variable that is
// always 0 but whose value vbcc doesn't know at compile time. (The test is
// written with '>' because vbcc warns about a '< 0' comparison of an unsigned
// value.)
// A result type narrower than an int is promoted to int. So its signedness is
// determined by storing the complement of '*result' and checking whether one
// of the two values is negative. The original value is restored right away.
// This happens before 'a' and 'b' are evaluated (the conditional operator
// sequences it). So ckd_add(&x, x, 1) works. 'a' and 'b' are evaluated exactly
// once. The 'result' expression may be evaluated more than once and must not
// have side effects.
// The typed functions in <ext/ckdint.h> are faster for operands and a result
// of the same type.

#define __CKD_ADD   0
#define __CKD_SUB   1
#define __CKD_MUL   2

// The header uses int instead of bool, __INT_MAX instead of INT_MAX and
// __size_t instead of size_t so that it doesn't expose the names of other
// headers
extern int __ckd_op(int op, void* _Nonnull result, __size_t rsize, int rsigned, unsigned long long a, int asigned, unsigned long long b, int bsigned);

// Always 0. Not a constant so that ?: and comparisons that use it are evaluated
// at runtime (see above)
extern const int __ckd_zero;

#define __ckd_issigned(__x) \
(!(((__ckd_zero ? (__x) : 0) - 1) > __ckd_zero))

// True if the int value 'v' is negative. Tests the sign bit without a '< 0'
// comparison which vbcc flags if 'v' was promoted from an unsigned type. No
// constant arithmetic either (see above)
#define __ckd_isneg_int(__v) \
((unsigned int)(__v) > (unsigned int)__INT_MAX)

// Signedness of a result type narrower than int. Non-destructive: ~x is stored
// and then x again. A signed type has a negative x or ~x. An unsigned one never
#define __ckd_narrow_issigned(__r) \
(__ckd_isneg_int(*(__r)) || (__ckd_isneg_int(*(__r) = ~*(__r)) ? ((*(__r) = ~*(__r)), 1) : ((*(__r) = ~*(__r)), 0)))

#define __ckd_rsigned(__r) \
((sizeof(*(__r)) < sizeof(int)) ? __ckd_narrow_issigned(__r) : __ckd_issigned(*(__r)))

#define __ckd_call(__op, __r, __rs, __a, __b) \
__ckd_op(__op, (__r), sizeof(*(__r)), __rs, (unsigned long long)(__a), __ckd_issigned(__a), (unsigned long long)(__b), __ckd_issigned(__b))

// The signedness of the result type is determined first. Only one of the two
// calls is executed
#define __ckd(__op, __r, __a, __b) \
(__ckd_rsigned(__r) ? __ckd_call(__op, __r, 1, __a, __b) : __ckd_call(__op, __r, 0, __a, __b))

#define ckd_add(__r, __a, __b) __ckd(__CKD_ADD, __r, __a, __b)
#define ckd_sub(__r, __a, __b) __ckd(__CKD_SUB, __r, __a, __b)
#define ckd_mul(__r, __a, __b) __ckd(__CKD_MUL, __r, __a, __b)

__CPP_END

#endif /* _STDCKDINT_H */
