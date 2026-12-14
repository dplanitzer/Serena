//
//  ext/ckdint.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _EXT_CKDINT_H
#define _EXT_CKDINT_H 1

#include <_cmndef.h>
#include <stdbool.h>

__CPP_BEGIN

// Checked integer arithmetic for operands and a result of the same type. These
// are typed versions of the C23 ckd_add(), ckd_sub() and ckd_mul() macros
// (<stdckdint.h>) with the same semantics: '*result' receives the
// mathematical result of 'a' op 'b' reduced to the width of the type (two's
// complement wrap-around). The functions return true if the mathematical result
// doesn't fit into the type (overflow) and false otherwise.
// The 68k versions are written in assembly and use the CPU's overflow (V) and
// carry (C) flags.

extern bool ckd_int_add(int* _Nonnull result, int a, int b);
extern bool ckd_int_sub(int* _Nonnull result, int a, int b);
extern bool ckd_int_mul(int* _Nonnull result, int a, int b);

extern bool ckd_uint_add(unsigned int* _Nonnull result, unsigned int a, unsigned int b);
extern bool ckd_uint_sub(unsigned int* _Nonnull result, unsigned int a, unsigned int b);
extern bool ckd_uint_mul(unsigned int* _Nonnull result, unsigned int a, unsigned int b);

extern bool ckd_long_add(long* _Nonnull result, long a, long b);
extern bool ckd_long_sub(long* _Nonnull result, long a, long b);
extern bool ckd_long_mul(long* _Nonnull result, long a, long b);

extern bool ckd_ulong_add(unsigned long* _Nonnull result, unsigned long a, unsigned long b);
extern bool ckd_ulong_sub(unsigned long* _Nonnull result, unsigned long a, unsigned long b);
extern bool ckd_ulong_mul(unsigned long* _Nonnull result, unsigned long a, unsigned long b);

extern bool ckd_llong_add(long long* _Nonnull result, long long a, long long b);
extern bool ckd_llong_sub(long long* _Nonnull result, long long a, long long b);
extern bool ckd_llong_mul(long long* _Nonnull result, long long a, long long b);

extern bool ckd_ullong_add(unsigned long long* _Nonnull result, unsigned long long a, unsigned long long b);
extern bool ckd_ullong_sub(unsigned long long* _Nonnull result, unsigned long long a, unsigned long long b);
extern bool ckd_ullong_mul(unsigned long long* _Nonnull result, unsigned long long a, unsigned long long b);

__CPP_END

#endif /* _EXT_CKDINT_H */
