//
//  setjmp_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <setjmp.h>
#include <string.h>
#include "asserts.h"


static jmp_buf  gEnv;


// Keeps many doubles alive at the same time so that the compiler has to use the
// non-volatile FPU registers fp2 - fp7. Then jumps back with 'val'.
static void clobber_and_jump(int val)
{
    volatile double s = 1.0;
    double a = s * 2.0, b = s * 3.0, c = s * 5.0, d = s * 7.0;
    double e = s * 11.0, f = s * 13.0, g = s * 17.0, h = s * 19.0;

    s = a * b + c * d - e * f + g * h + (a + b) * (c + d) * (e + f) * (g + h);
    longjmp(gEnv, val);
}

// Called through a volatile function pointer to keep the compiler from inlining
static void (* volatile gJump)(int) = clobber_and_jump;


void setjmp_test(int argc, char *argv[])
{
    #if 0
    volatile int r = -1;
    volatile int count = 0;
    char buf[8];
    double x = 1.5;

    memcpy(buf, "serena", 7);

    // longjmp(env, 0) makes setjmp return 1. Note that C99 7.13.1.1 only allows
    // setjmp in a few contexts, e.g. as the controlling expression of a switch
    switch (setjmp(gEnv)) {
        case 0:     gJump(0); break;
        case 1:     r = 1; break;
        default:    r = 99; break;
    }
    assert_int_eq(1, r);

    // setjmp returns 0, 42, 43 and then 44. Jumping back several times checks
    // that sp doesn't drift
    if (setjmp(gEnv) < 44) {
        count++;
        gJump(41 + count);
    }
    assert_int_eq(3, count);

    // Locals that weren't changed after setjmp keep their values
    assert_true(strcmp(buf, "serena") == 0);
    assert_double_eq(1.5, x);
    assert_double_eq(3.0, x * 2.0);
    #endif
}
