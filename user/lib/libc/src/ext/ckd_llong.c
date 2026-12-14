//
//  ckd_llong.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//
#include "__ckdint.h"


// The 68k versions of add and sub are in arch/m68k/ckd_llong.s
#if !defined(__M68K__)
__CKD_SIGNED_ADD(ckd_llong_add, long long, unsigned long long, LLONG_MIN, LLONG_MAX)
__CKD_SIGNED_SUB(ckd_llong_sub, long long, unsigned long long, LLONG_MIN, LLONG_MAX)

__CKD_UNSIGNED_ADD(ckd_ullong_add, unsigned long long)
__CKD_UNSIGNED_SUB(ckd_ullong_sub, unsigned long long)
#endif

// The 68k has no 64 x 64 bit multiply instruction. Multiplication is portable C
// on all platforms
__CKD_SIGNED_MUL(ckd_llong_mul, long long, unsigned long long, LLONG_MIN, LLONG_MAX)
__CKD_UNSIGNED_MUL(ckd_ullong_mul, unsigned long long, ULLONG_MAX)
