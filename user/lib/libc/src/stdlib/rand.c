//
//  rand.c
//  libc
//
//  Created by Dietmar Planitzer on 2/27/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <stdlib.h>


// srand() multiplies the seed by an odd constant (2^32 / golden ratio). This is
// a one-to-one mapping of 32 bit values, so different seeds still give different
// sequences (except for the seed that maps to 0xffffffff, which rand_r() also uses
// for a 0 state), but small and consecutive seeds no longer start with similar
// values.
#define __RAND_SEED_SCRAMBLE    0x9e3779b9u

// Starts with the scrambled seed 1 because C99 requires that rand() without a
// prior srand() call generates the same sequence as srand(1)
static unsigned int __gSeed = 1u * __RAND_SEED_SCRAMBLE;

void srand(unsigned int seed)
{
    __gSeed = seed * __RAND_SEED_SCRAMBLE;
}

int rand(void)
{
    return rand_r(&__gSeed);
}
