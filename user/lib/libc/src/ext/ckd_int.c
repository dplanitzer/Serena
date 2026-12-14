//
//  ckd_int.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//
// The 68k versions are in arch/m68k/ckd_int.s
#if !defined(__M68K__)
#include "__ckdint.h"


__CKD_SIGNED_ADD(ckd_int_add, int, unsigned int, INT_MIN, INT_MAX)
__CKD_SIGNED_SUB(ckd_int_sub, int, unsigned int, INT_MIN, INT_MAX)
__CKD_SIGNED_MUL(ckd_int_mul, int, unsigned int, INT_MIN, INT_MAX)

__CKD_UNSIGNED_ADD(ckd_uint_add, unsigned int)
__CKD_UNSIGNED_SUB(ckd_uint_sub, unsigned int)
__CKD_UNSIGNED_MUL(ckd_uint_mul, unsigned int, UINT_MAX)

#endif
