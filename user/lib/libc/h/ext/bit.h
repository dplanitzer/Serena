//
//  ext/bit.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 1/7/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _EXT_BIT_H
#define _EXT_BIT_H 1

#include <_cmndef.h>
#include <stdbool.h>
#include <stddef.h>
#include <ext/limits.h>

__CPP_BEGIN

unsigned int leading_zeros_uc(unsigned char val);
unsigned int leading_zeros_us(unsigned short val);
#define leading_zeros_ui(__n) leading_zeros_ul((unsigned long)(__n))
unsigned int leading_zeros_ul(unsigned long val);
unsigned int leading_zeros_ull(unsigned long long val);


unsigned int leading_ones_uc(unsigned char val);
unsigned int leading_ones_us(unsigned short val);
#define leading_ones_ui(__n) leading_ones_ul((unsigned long)(__n))
unsigned int leading_ones_ul(unsigned long val);
unsigned int leading_ones_ull(unsigned long long val);


extern bool ispow2_ul(unsigned long n);
extern bool ispow2_ull(unsigned long long n);

#define ispow2_ui(__n)\
ispow2_ul((unsigned long)(__n))

#if SIZE_WIDTH == 32
#define ispow2_sz(__n) \
ispow2_ul((unsigned long)(__n))
#elif SIZE_WIDTH == 64
#define ispow2_sz(__n) \
ispow2_ull((unsigned long long)(__n))
#else
#error "unable to define ispow2_sz()"
#endif


extern unsigned long pow2_ceil_ul(unsigned long n);
extern unsigned long long pow2_ceil_ull(unsigned long long n);

#define pow2_ceil_ui(__n)\
(unsigned int)pow2_ceil_ul((unsigned long)(__n))

#if SIZE_WIDTH == 32
#define pow2_ceil_sz(__n) \
(size_t)pow2_ceil_ul((unsigned long)(__n))
#elif SIZE_WIDTH == 64
#define pow2_ceil_sz(__n) \
(size_t)pow2_ceil_ull((unsigned long long)(__n))
#else
#error "unable to define pow2_ceil_sz()"
#endif


extern unsigned int log2_ceil_ul(unsigned long n);
extern unsigned int log2_ceil_ull(unsigned long long n);

#define log2_ceil_ui(__n)\
log2_ceil_ul((unsigned long)(__n))

#if SIZE_WIDTH == 32
#define log2_ceil_sz(__n) \
log2_ceil_ul((unsigned long)(__n))
#elif SIZE_WIDTH == 64
#define log2_ceil_sz(__n) \
log2_ceil_ull((unsigned long long)(__n))
#else
#error "unable to define log2_ceil_sz()"
#endif

__CPP_END

#endif /* _EXT_BIT_H */
