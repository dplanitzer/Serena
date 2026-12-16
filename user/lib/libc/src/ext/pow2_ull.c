//
//  ext/pow2_ull.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/26/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <ext/bit.h>


bool ispow2_ull(unsigned long long n)
{
    return (n && (n & (n - 1ull)) == 0ull) ? true : false;
}

// Returns the smallest power of 2 that is >= 'n'. Returns 1 for 'n' == 0 and 0
// if the power of 2 doesn't fit into the type.
unsigned long long pow2_ceil_ull(unsigned long long n)
{
    if (n && !(n & (n - 1))) {
        return n;
    } else {
        const unsigned long long topBit = ~(~0ull >> 1);
        unsigned long long p = 1;
        
        while (p < n) {
            if (p == topBit) {
                // 'n' > 2^(width - 1): no power of 2 >= 'n' fits
                return 0;
            }
            p <<= 1;
        }
        
        return p;
    }
}
