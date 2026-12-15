//
//  float.h
//  libm, libsc
//
//  Created by Dietmar Planitzer on 2/13/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef _FLOAT_H
#define _FLOAT_H 1

#include <_dmdef.h>

#define DECIMAL_DIG 17
#define FLT_RADIX   2

#define FLT_MANT_DIG    24
#define FLT_EPSILON     1.19209290e-07f
#define FLT_DIG         6

#define FLT_MIN_EXP     (-125)
#define FLT_MIN         1.17549435e-38f
#define FLT_MIN_10_EXP  (-37)
#define FLT_MAX_EXP     128

#define FLT_MAX         3.40282347e+38f
#define FLT_MAX_10_EXP  38

#define FLT_WIDTH       32


#define DBL_MANT_DIG    53
#define DBL_EPSILON     2.2204460492503131e-16
#define DBL_DIG         15

#define DBL_MIN_EXP     (-1021)
#define DBL_MIN         2.2250738585072014e-308
#define DBL_MIN_10_EXP  (-307)

#define DBL_MAX_EXP     1024
#define DBL_MAX         1.7976931348623157e+308
#define DBL_MAX_10_EXP  308

#define DBL_WIDTH       64


#ifdef __VBCC__
// vbcc: long double is the same type as double
#define LDBL_MANT_DIG   DBL_MANT_DIG
#define LDBL_EPSILON    2.2204460492503131e-16L
#define LDBL_DIG        DBL_DIG

#define LDBL_MIN_EXP    DBL_MIN_EXP
#define LDBL_MIN        2.2250738585072014e-308L
#define LDBL_MIN_10_EXP DBL_MIN_10_EXP

#define LDBL_MAX_EXP    DBL_MAX_EXP
#define LDBL_MAX        1.7976931348623157e+308L
#define LDBL_MAX_10_EXP DBL_MAX_10_EXP

#define LDBL_WIDTH      DBL_WIDTH
#else
// 68881/68882 extended precision
#define LDBL_MANT_DIG   64
#define LDBL_EPSILON    1.0842021724855044340e-19L
#define LDBL_DIG        18

#define LDBL_MIN_EXP    (-16382)
#define LDBL_MIN        1.68105157155604675313e-4932L
#define LDBL_MIN_10_EXP (-4931)

#define LDBL_MAX_EXP    16384
#define LDBL_MAX        1.1897314953572317650e+4932L
#define LDBL_MAX_10_EXP 4932

#define LDBL_WIDTH      96
#endif


#if defined(__M68K__) || defined(__i386__)
#define FLT_EVAL_METHOD 2
#elif defined(__x86_64__) || defined(__arm__)
#define FLT_EVAL_METHOD 0
#else
#define FLT_EVAL_METHOD -1
#endif


#if defined(__M68K__) || defined(__i386__) || defined(__x86_64__) || defined(__arm__)
#define FLT_ROUNDS 1
#else
#define FLT_ROUNDS -1
#endif

#endif /* _FLOAT_H */
