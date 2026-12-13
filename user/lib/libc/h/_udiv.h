//
//  _udiv.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/12/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __UDIV_H
#define __UDIV_H 1

#include <_cmndef.h>

__CPP_BEGIN

// Unsigned versions of div(), ldiv() and lldiv(). Not part of <stdlib.h>
// because C99 doesn't reserve these names for the implementation.
typedef struct udiv_t { unsigned int quot; unsigned int rem; } udiv_t;
typedef struct uldiv_t { unsigned long quot; unsigned long rem; } uldiv_t;
typedef struct ulldiv_t { unsigned long long quot; unsigned long long rem; } ulldiv_t;

extern udiv_t udiv(unsigned int x, unsigned int y);
extern uldiv_t uldiv(unsigned long x, unsigned long y);
extern ulldiv_t ulldiv(unsigned long long x, unsigned long long y);

__CPP_END

#endif /* __UDIV_H */
