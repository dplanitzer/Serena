//
//  dremf.c
//  libm
//
//  Created by Dietmar Planitzer on 12/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <math.h>

// openlibm declares this BSD name of remainderf() but doesn't implement it
float dremf(float x, float y)
{
    return remainderf(x, y);
}
