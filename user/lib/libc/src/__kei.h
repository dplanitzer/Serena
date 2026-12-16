//
//  __kei.h
//  libc
//
//  Created by Dietmar Planitzer on 12/30/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef ___KEI_H
#define ___KEI_H 1

#include <_cmndef.h>
#include <kpi/kei.h>

// The kei table belongs to the kernel and is shared by all processes. It must
// never be written to.
extern const kei_func_t* __gKeiTab;

#endif /* ___KEI_H */
