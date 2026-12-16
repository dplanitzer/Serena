//
//  ext/math.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 9/6/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _EXT_MATH_H
#define _EXT_MATH_H 1

#include <stdint.h>

// Note that these macros evaluate their arguments more than once. __abs() of
// the most negative value of a signed type is undefined.

#define __abs(x) (((x) < 0) ? -(x) : (x))

#ifndef __MIN_MAX_DEFINED
#define __min(x, y) (((x) < (y) ? (x) : (y)))
#define __max(x, y) (((x) > (y) ? (x) : (y)))
#define __MIN_MAX_DEFINED 1
#endif

#define __clamp(v, lw, up) ((v) < (lw) ? (lw) : ((v) > (up) ? (up) : (v)))


// Round 'x' up or down to a multiple of '__align' which must be a power of 2.
// The low bits are subtracted instead of masked off with ~(__align - 1): that
// mask would be computed in the type of '__align' and clear the upper bits of a
// wider 'x' (e.g. a 64 bit offset and a 32 bit unsigned alignment).
#define __Ceil_PowerOf2(x, __align) \
(((x) + ((__align)-1)) - (((x) + ((__align)-1)) & ((__align)-1)))
#define __Floor_PowerOf2(x, __align) \
((x) - ((x) & ((__align)-1)))

#define __Ceil_Ptr_PowerOf2(x, __align)     ((void*)__Ceil_PowerOf2((uintptr_t)(x), (uintptr_t)(__align)))
#define __Floor_Ptr_PowerOf2(x, __align)     ((void*)__Floor_PowerOf2((uintptr_t)(x), (uintptr_t)(__align)))

#endif /* _EXT_MATH_H */
