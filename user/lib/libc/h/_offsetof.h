// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef __OFFSETOF_H
#define __OFFSETOF_H 1

#include <_dmdef.h>

#if defined(__VBCC__)
#define offsetof(type, member) __offsetof(type, member)
#elif defined(__GNUC__) || defined(__clang__)
#define offsetof(type, member) __builtin_offsetof(type, member)
#else
#define offsetof(type, member) \
    ((__size_t)((char *)&((type *)0)->member - (char *)0))
#endif

#endif /* __OFFSETOF_H */
