// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <__stdlib.h>
#include <serena/process.h>


const proc_ctx_t* _Nonnull proc_context(void)
{
    return __gProcCtx;
}
