// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <ext/bit.h>
#include <limits.h>


#if !defined(__M68K__)
#if ULONG_MAX == 0xffffffffUL
// unsigned long is half as wide as unsigned long long
unsigned int leading_zeros_ull(unsigned long long val)
{
    unsigned int n = leading_zeros_ul((unsigned long)(val >> 32));
    if (n == 32) {
        n += leading_zeros_ul((unsigned long)(val & 0xffffffffull)); 
    }
    return n;
}
#else
// unsigned long is as wide as unsigned long long (LP64)
unsigned int leading_zeros_ull(unsigned long long val)
{
    return leading_zeros_ul((unsigned long)val);
}
#endif

unsigned int leading_ones_ull(unsigned long long val)
{
    return leading_zeros_ull(~val);
}
#endif
