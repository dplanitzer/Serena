//
//  ckd_long.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//
// The 68k versions are in arch/m68k/ckd_int.s. int and long are both 32 bits
// wide on the 68k and share the code there
#if !defined(__M68K__)
#include "__ckdint.h"


__CKD_SIGNED_ADD(ckd_long_add, long, unsigned long, LONG_MIN, LONG_MAX)
__CKD_SIGNED_SUB(ckd_long_sub, long, unsigned long, LONG_MIN, LONG_MAX)
__CKD_SIGNED_MUL(ckd_long_mul, long, unsigned long, LONG_MIN, LONG_MAX)

__CKD_UNSIGNED_ADD(ckd_ulong_add, unsigned long)
__CKD_UNSIGNED_SUB(ckd_ulong_sub, unsigned long)
__CKD_UNSIGNED_MUL(ckd_ulong_mul, unsigned long, ULONG_MAX)

#endif
