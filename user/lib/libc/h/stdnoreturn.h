// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef _STDNORETURN_H
#define _STDNORETURN_H 1

#include <_noreturn.h>

// noreturn is an attribute name in C++ ([[noreturn]]) which this macro would break
#ifndef __cplusplus
#ifndef noreturn
#define noreturn _Noreturn
#endif
#endif

#endif /* _STDNORETURN_H */
