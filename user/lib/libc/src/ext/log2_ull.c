//
//  ext/log2_ull.c
//  lib, libsc
//
//  Created by Dietmar Planitzer on 12/26/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <ext/bit.h>


// Returns the base 2 logarithm of 'n' rounded up to the next integer: the
// exponent of the smallest power of 2 that is >= 'n'. Returns 0 for 'n' <= 1 and
// the width of the type if 'n' is greater than its largest power of 2.
unsigned int log2_ceil_ull(unsigned long long n)
{
    const unsigned long long topBit = ~(~0ull >> 1);
    unsigned long long p = 1ull;
    unsigned int b = 0;
        
    while (p < n) {
        if (p == topBit) {
            // Shifting further would lose the bit: 'n' > 2^(width - 1)
            return b + 1;
        }
        p <<= 1ull;
        b++;
    }
        
    return b;
}
