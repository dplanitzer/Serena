//
//  stddef.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDDEF_H
#define _STDDEF_H 1

#include <_dmdef.h>
#include <_size.h>
#include <_null.h>
#include <_offsetof.h>
#include <_wchar.h>

typedef __ptrdiff_t ptrdiff_t;

// An object type whose alignment is the greatest fundamental alignment (C11)
typedef struct max_align_t {
    long long   __ll;
    long double __ld;
} max_align_t;

#endif /* _STDDEF_H */
