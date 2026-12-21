// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef ___KEI_H
#define ___KEI_H 1

#include <_cmndef.h>
#include <kpi/kei.h>

// The kei table belongs to the kernel and is shared by all processes. It must
// never be written to.
extern const kei_func_t* __gKeiTab;

#endif /* ___KEI_H */
