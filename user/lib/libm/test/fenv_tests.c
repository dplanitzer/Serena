//
//  fenv_tests.c
//  libm tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <serena/exception.h>
#include "asserts.h"

static const int gExcepts[] = {
    FE_DIVBYZERO, FE_INEXACT, FE_INVALID, FE_OVERFLOW, FE_UNDERFLOW
};
#define EXCEPT_COUNT    (sizeof(gExcepts) / sizeof(gExcepts[0]))


// feraiseexcept() executes real FPU operations and thus overflow and underflow
// also raise inexact
static int _raised(int e)
{
    return (e & (FE_OVERFLOW | FE_UNDERFLOW)) ? e | FE_INEXACT : e;
}

// Raising, testing and clearing individual exceptions. Each one must map to
// its own FPSR accrued exception bit.
void fenv_except_test(int argc, char *argv[])
{
    // FE_ALL_EXCEPT must be a single, parenthesized expression
    assert_int_eq(0, 0 & FE_ALL_EXCEPT);

    for (size_t i = 0; i < EXCEPT_COUNT; i++) {
        const int e = gExcepts[i];

        assert_int_eq(0, feclearexcept(FE_ALL_EXCEPT));
        assert_int_eq(0, fetestexcept(FE_ALL_EXCEPT));

        assert_int_eq(0, feraiseexcept(e));
        assert_int_eq(_raised(e), fetestexcept(FE_ALL_EXCEPT));
        assert_int_eq(e, fetestexcept(e));

        assert_int_eq(0, feclearexcept(FE_ALL_EXCEPT));
        assert_int_eq(0, fetestexcept(FE_ALL_EXCEPT));

        // fesetexcept() sets exactly the requested flags
        assert_int_eq(0, fesetexcept(e));
        assert_int_eq(e, fetestexcept(FE_ALL_EXCEPT));
    }

    // Clearing one exception keeps the others
    feclearexcept(FE_ALL_EXCEPT);
    feraiseexcept(FE_INVALID | FE_DIVBYZERO);
    feclearexcept(FE_DIVBYZERO);
    assert_int_eq(FE_INVALID, fetestexcept(FE_ALL_EXCEPT));

    feclearexcept(FE_ALL_EXCEPT);
}

void fenv_flag_test(int argc, char *argv[])
{
    fexcept_t flags;

    feclearexcept(FE_ALL_EXCEPT);
    feraiseexcept(FE_INVALID | FE_DIVBYZERO);

    assert_int_eq(0, fegetexceptflag(&flags, FE_ALL_EXCEPT));
    assert_int_eq(FE_INVALID, fetestexceptflag(&flags, FE_INVALID));
    assert_int_eq(FE_INVALID | FE_DIVBYZERO, fetestexceptflag(&flags, FE_ALL_EXCEPT));
    assert_int_eq(0, fetestexceptflag(&flags, FE_OVERFLOW));

    // Restore only FE_DIVBYZERO
    feclearexcept(FE_ALL_EXCEPT);
    assert_int_eq(0, fesetexceptflag(&flags, FE_DIVBYZERO));
    assert_int_eq(FE_DIVBYZERO, fetestexcept(FE_ALL_EXCEPT));

    // Exceptions in 'excepts' that are not in 'flags' are cleared, others are
    // left alone
    feraiseexcept(FE_OVERFLOW | FE_UNDERFLOW);
    fegetexceptflag(&flags, FE_OVERFLOW);
    feclearexcept(FE_OVERFLOW);
    feraiseexcept(FE_INEXACT);
    assert_int_eq(0, fesetexceptflag(&flags, FE_OVERFLOW | FE_INEXACT));
    assert_int_eq(FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW, fetestexcept(FE_ALL_EXCEPT));

    feclearexcept(FE_ALL_EXCEPT);
}

// Real floating point operations must raise the matching exceptions
void fenv_arith_test(int argc, char *argv[])
{
    volatile double zero = 0.0;
    volatile double zero2 = 0.0;    // vbcc folds x / x to 1.0, even if x is volatile
    volatile double big = DBL_MAX;
    volatile double r;

    feclearexcept(FE_ALL_EXCEPT);
    r = 1.0 / zero;
    assert_true(fetestexcept(FE_DIVBYZERO) != 0);
    assert_int_eq(0, fetestexcept(FE_INVALID));

    feclearexcept(FE_ALL_EXCEPT);
    r = zero / zero2;
    assert_true(fetestexcept(FE_INVALID) != 0);
    assert_int_eq(0, fetestexcept(FE_DIVBYZERO));

    feclearexcept(FE_ALL_EXCEPT);
    r = big * 2.0;
    assert_true(fetestexcept(FE_OVERFLOW) != 0);

    feclearexcept(FE_ALL_EXCEPT);
    r = sqrt(-1.0);
    assert_true(isnan(r));
    assert_true(fetestexcept(FE_INVALID) != 0);

    feclearexcept(FE_ALL_EXCEPT);
}

void fenv_round_test(int argc, char *argv[])
{
    static const int modes[] = {FE_TONEAREST, FE_TOWARDZERO, FE_DOWNWARD, FE_UPWARD};
    volatile double one = 1.0, three = 3.0;
    volatile double up, down;

    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        assert_int_eq(0, fesetround(modes[i]));
        assert_int_eq(modes[i], fegetround());
    }
    assert_true(fesetround(-1) != 0);
    assert_int_eq(FE_UPWARD, fegetround());

    // The rounding mode affects arithmetic
    fesetround(FE_UPWARD);
    up = one / three;
    fesetround(FE_DOWNWARD);
    down = one / three;
    assert_true(up > down);

    assert_int_eq(0, fesetround(FE_TONEAREST));
}

// Enabling/disabling traps must not change the rounding mode. Note that we
// don't actually enable any traps because a trap would end the test.
void fenv_traps_test(int argc, char *argv[])
{
    fesetround(FE_TOWARDZERO);

    assert_int_eq(0, fedisableexcept(FE_ALL_EXCEPT));
    assert_int_eq(FE_TOWARDZERO, fegetround());
    assert_int_eq(0, fedisableexcept(FE_DIVBYZERO));
    assert_int_eq(FE_TOWARDZERO, fegetround());

    fesetround(FE_TONEAREST);
}

void fenv_env_test(int argc, char *argv[])
{
    fenv_t env;
    femode_t mode;

    // fegetenv()/fesetenv()
    feclearexcept(FE_ALL_EXCEPT);
    fesetround(FE_UPWARD);
    fesetexcept(FE_OVERFLOW);
    assert_int_eq(0, fegetenv(&env));
    fesetround(FE_TONEAREST);
    feclearexcept(FE_ALL_EXCEPT);
    assert_int_eq(0, fesetenv(&env));
    assert_int_eq(FE_UPWARD, fegetround());
    assert_int_eq(FE_OVERFLOW, fetestexcept(FE_ALL_EXCEPT));

    // FE_DFL_ENV
    assert_int_eq(0, fesetenv(FE_DFL_ENV));
    assert_int_eq(FE_TONEAREST, fegetround());
    assert_int_eq(0, fetestexcept(FE_ALL_EXCEPT));

    // feholdexcept() clears the exceptions, feupdateenv() merges them
    feraiseexcept(FE_DIVBYZERO);
    assert_int_eq(0, feholdexcept(&env));
    assert_int_eq(0, fetestexcept(FE_ALL_EXCEPT));
    feraiseexcept(FE_INVALID);
    assert_int_eq(0, feupdateenv(&env));
    assert_int_eq(FE_DIVBYZERO | FE_INVALID, fetestexcept(FE_ALL_EXCEPT));

    // fegetmode()/fesetmode()
    fesetround(FE_DOWNWARD);
    assert_int_eq(0, fegetmode(&mode));
    fesetround(FE_TONEAREST);
    assert_int_eq(0, fesetmode(&mode));
    assert_int_eq(FE_DOWNWARD, fegetround());

    fesetenv(FE_DFL_ENV);
}


static int _fenv_trap_handler(void* arg, const excpt_info_t* _Nonnull ei)
{
    if (ei->code == EXCPT_FLT_DIVIDE_BY_ZERO) {
        printf("trapped: code: %d, cpu_code: %d, PC: %p\n", ei->code, ei->cpu_code, ei->pc);
        puts("ok");

        // Exit instead of returning because the FPU would re-trap on return
        // unless the handler clears the pending exception in the FPU state
        _Exit(EXIT_SUCCESS);
        /* NOT REACHED */
    }

    return EXCPT_ABORT_EXECUTION;
}

// feraiseexcept() must trap if the trap for the exception is enabled. This test
// ends the process from inside the exception handler and is thus not part of
// 'all'.
void fenv_raise_trap_test(int argc, char *argv[])
{
    excpt_handler_t h;

    h.func = _fenv_trap_handler;
    h.arg = NULL;
    assert_ok(excpt_sethandler(0, &h, NULL));

    feclearexcept(FE_ALL_EXCEPT);
    feenableexcept(FE_DIVBYZERO);

    // Must not trap: only fesetexcept() is used
    fesetexcept(FE_DIVBYZERO);
    feclearexcept(FE_ALL_EXCEPT);

    feraiseexcept(FE_DIVBYZERO);

    // -> should not get here
    fedisableexcept(FE_ALL_EXCEPT);
    Assert(__func__, __LINE__, "feraiseexcept(FE_DIVBYZERO) did not trap");
}
