//
//  rand_r.c
//  libc
//
//  Created by Dietmar Planitzer on 2/7/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>


#if 1
// SHR3 random number generator (Marsaglia xorshift). The shifts must be done on
// an unsigned 32 bit value. The full 32 bit state is stored in 'seed' and the low
// 31 bits are returned so that the result is in [0, RAND_MAX]
int rand_r(unsigned int * _Nonnull seed)
{
    unsigned int shr3 = *seed;

    // the state must not be 0 because xorshift would then return 0 forever
    if (shr3 == 0) {
        shr3 = 0xffffffffu;
    }
    shr3 ^= (shr3 << 13);
    shr3 ^= (shr3 >> 17);
    shr3 ^= (shr3 << 5);
    
    *seed = shr3;

    return (int)(shr3 & RAND_MAX);
}
#else
// Based on:
// Random number generators: good ones are hard to find
// ACM October 1988 Volume 31 Number 10
// Page 1195
int rand_r(unsigned int * _Nonnull seed)
{
    // Only seeds in [1, m-1] are valid. 0 and m would repeat forever
    int iSeed = (int)(*seed % 2147483647u);
    if (iSeed == 0) {
        iSeed = 1;
    }

    const int a = 16807;
    const int m = 2147483647;
    const int q = 127773;
    const int r = 2836;
    const int hi = iSeed / q;
    const int lo = iSeed % q;
    const int test = a * lo - r * hi;

    iSeed = (test > 0) ? test : test + m;
    *seed = (unsigned int)iSeed;

    return iSeed;   // [1, RAND_MAX - 1]
}
#endif