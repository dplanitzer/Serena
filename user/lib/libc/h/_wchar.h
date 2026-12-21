// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef __WCHAR_H
#define __WCHAR_H 1

#include <_dmdef.h>

// A wchar_t holds a UTF-32 character (see __wchar32_t in _dmdef.h). wchar_t is a
// built-in type in C++
#ifndef __cplusplus
typedef __wchar32_t wchar_t;
#endif

#endif /* __WCHAR_H */
