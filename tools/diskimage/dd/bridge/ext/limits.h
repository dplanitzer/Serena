//
//  ext/limits.h
//  diskimage
//
//  Created by Dietmar Planitzer on 12/24/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _DI_LIMITS_H
#define _DI_LIMITS_H 1

#include <limits.h>

// The dd package is compiled as pure C without any host POSIX declarations, so
// the POSIX and Serena limits that the kernel sources need are defined here.
// They follow the bridge's types in kpi/types.h: off_t is always a long long
// and ssize_t is a ptrdiff_t, whose width depends on the host's data model.

#define OFF_MAX     0x7fffffffffffffffll
#define OFF_MIN     (-OFF_MAX - 1ll)
#define OFF_WIDTH   64

#if defined(_WIN64) || defined(__LP64__) || defined(_LP64)
#ifndef SSIZE_MAX
#define SSIZE_MAX   0x7fffffffffffffffll
#endif
#define SSIZE_MIN   (-SSIZE_MAX - 1ll)
#define SSIZE_WIDTH 64
#ifndef SIZE_WIDTH
#define SIZE_WIDTH  64
#endif
#else
#ifndef SSIZE_MAX
#define SSIZE_MAX   0x7fffffffl
#endif
#define SSIZE_MIN   (-SSIZE_MAX - 1l)
#define SSIZE_WIDTH 32
#ifndef SIZE_WIDTH
#define SIZE_WIDTH  32
#endif
#endif

// SIZE_MAX is defined in <stdint.h>

#endif /* _DI_LIMITS_H */
