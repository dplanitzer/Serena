//
//  math_tests.c
//  libm tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <float.h>
#include <math.h>
#include "asserts.h"


void m_types_test(int argc, char *argv[])
{
    // FLT_EVAL_METHOD == 2
    assert_int_eq(sizeof(long double), sizeof(float_t));
    assert_int_eq(sizeof(long double), sizeof(double_t));

    assert_int_eq(FP_ILOGB0, ilogb(0.0));
    assert_int_eq(FP_ILOGBNAN, ilogb(NAN));
}

void m_ldexp_test(int argc, char *argv[])
{
    assert_true(ldexp(1.0, 3) == 8.0);
    assert_true(ldexp(3.0, 0) == 3.0);
    assert_true(ldexp(1.0, -1) == 0.5);
    assert_true(isinf(ldexp(1.0, 2000)));

    assert_true(ldexpf(1.0f, 3) == 8.0f);
    assert_true(ldexpf(1.0f, -1) == 0.5f);
}

void m_bsd_test(int argc, char *argv[])
{
    assert_true(isinff(INFINITY) != 0);
    assert_true(isinff(-INFINITY) != 0);
    assert_int_eq(0, isinff(1.0f));
    assert_int_eq(0, isinff(NAN));

    assert_true(isnanf(NAN) != 0);
    assert_int_eq(0, isnanf(1.0f));
    assert_int_eq(0, isnanf(INFINITY));
}

// long double == double on vbcc
void m_long_double_test(int argc, char *argv[])
{
    long double ip, s, c;
    int e, q, sg;

    assert_int_eq(sizeof(double), sizeof(long double));
    assert_int_eq(DBL_MANT_DIG, LDBL_MANT_DIG);
    assert_int_eq(DBL_MAX_EXP, LDBL_MAX_EXP);
    assert_true(LDBL_MAX == DBL_MAX);
    assert_true(LDBL_EPSILON == DBL_EPSILON);

    assert_true(sqrtl(4.0L) == 2.0L);
    assert_true(fabsl(-1.5L) == 1.5L);
    assert_true(powl(2.0L, 10.0L) == 1024.0L);
    assert_true(fmaxl(1.0L, 2.0L) == 2.0L);
    assert_true(fmal(2.0L, 3.0L, 4.0L) == 10.0L);
    assert_true(floorl(-1.5L) == -2.0L);
    assert_true(ceill(1.5L) == 2.0L);
    assert_true(truncl(-1.5L) == -1.0L);
    assert_true(copysignl(1.0L, -2.0L) == -1.0L);
    assert_true(ldexpl(1.0L, 4) == 16.0L);
    assert_true(scalbnl(1.0L, -2) == 0.25L);
    assert_int_eq(3, ilogbl(8.0L));
    assert_long_eq(3, lroundl(2.5L));
    assert_long_long_eq(2, llrintl(2.0L));
    assert_true(expl(0.0L) == 1.0L);
    assert_true(logl(1.0L) == 0.0L);

    assert_true(modfl(2.5L, &ip) == 0.5L);
    assert_true(ip == 2.0L);

    assert_true(frexpl(8.0L, &e) == 0.5L);
    assert_int_eq(4, e);

    assert_true(remquol(7.0L, 2.0L, &q) == -1.0L);
    assert_int_eq(4, q & 7);

    assert_true(isnan(nanl("")));

    sincosl(0.0L, &s, &c);
    assert_true(s == 0.0L);
    assert_true(c == 1.0L);

    assert_true(lgammal_r(1.0L, &sg) == 0.0L);
    assert_int_eq(1, sg);
}

void m_nexttoward_test(int argc, char *argv[])
{
    assert_true(nexttowardf(1.0f, 2.0L) == 1.0f + FLT_EPSILON);
    assert_true(nexttowardf(1.0f, 0.0L) == 1.0f - FLT_EPSILON / 2.0f);
    assert_true(nexttowardf(1.0f, 1.0L) == 1.0f);
    assert_true(nexttowardf(0.0f, 1.0L) > 0.0f);
    assert_true(isnan(nexttowardf(NAN, 1.0L)));

    // 'y' lies between 1.0f and the next float: must still step
    assert_true(nexttowardf(1.0f, 1.0L + 1.0e-10L) == 1.0f + FLT_EPSILON);

    assert_true(nexttoward(1.0, 2.0L) == 1.0 + DBL_EPSILON);
    assert_true(nexttoward(1.0, 0.0L) < 1.0);
    assert_true(nexttowardl(1.0L, 2.0L) == 1.0L + LDBL_EPSILON);
}

void m_exp2_test(int argc, char *argv[])
{
    assert_true(exp2(0.0) == 1.0);
    assert_true(exp2(10.0) == 1024.0);
    assert_true(exp2(-1.0) == 0.5);
    assert_true(fabs(exp2(0.5) - 1.41421356237309504880) < 1.0e-15);
    assert_true(isinf(exp2(2000.0)));
    assert_true(exp2(-2000.0) == 0.0);
    assert_true(isinf(exp2(INFINITY)));
    assert_true(exp2(-INFINITY) == 0.0);
    assert_true(isnan(exp2(NAN)));

    assert_true(exp2f(10.0f) == 1024.0f);
    assert_true(exp2f(-1.0f) == 0.5f);
    assert_true(isinf(exp2f(200.0f)));
    assert_true(isnan(exp2f(NAN)));

    assert_true(exp2l(10.0L) == 1024.0L);
}

void m_acoshf_test(int argc, char *argv[])
{
    assert_true(acoshf(1.0f) == 0.0f);
    assert_true(fabsf(acoshf(2.0f) - 1.3169579f) < 1.0e-6f);
    assert_true(isinf(acoshf(INFINITY)));
    assert_true(isnan(acoshf(0.5f)));
    assert_true(isnan(acoshf(NAN)));
}

void m_dremf_test(int argc, char *argv[])
{
    assert_true(dremf(7.0f, 2.0f) == -1.0f);
    assert_true(dremf(5.0f, 3.0f) == -1.0f);
    assert_true(dremf(6.0f, 3.0f) == 0.0f);
}

void m_sqrt_test(int argc, char *argv[])
{
    assert_true(sqrt(4.0) == 2.0);
    assert_true(sqrt(0.0) == 0.0);
    assert_true(signbit(sqrt(-0.0)));
    assert_true(fabs(sqrt(2.0) - 1.41421356237309504880) < 1.0e-15);
    assert_true(isinf(sqrt(INFINITY)));
    assert_true(isnan(sqrt(-4.0)));
    assert_true(isnan(sqrt(-INFINITY)));
    assert_true(isnan(sqrt(NAN)));

    assert_true(sqrtf(9.0f) == 3.0f);
    assert_true(isnan(sqrtf(-4.0f)));

    assert_true(sqrtl(16.0L) == 4.0L);
    assert_true(isnan(sqrtl(-4.0L)));
}
