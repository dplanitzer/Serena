// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "IODiskCommand.h"
#include <kern/kalloc.h>
#include <sched/mtx.h>


#define MAX_CACHED_COMMANDS 8

// All 0 by default by virtue of being in the BSS
static mtx_t    g_mtx;      // BSS which gives us effectively MTX_INIT
static queue_t  g_cache;
static size_t   g_cache_count;


errno_t IODiskCommand_Get(IODiskCommand* _Nullable * _Nonnull pOutCmd)
{
    IODiskCommand* cmd = NULL;

    mtx_lock(&g_mtx);
    if (!queue_empty(&g_cache)) {
        cmd = (IODiskCommand*)queue_remove_first(&g_cache);
        g_cache_count--;
    }
    mtx_unlock(&g_mtx);

    *pOutCmd = cmd;
    return (cmd) ? EOK : kalloc(sizeof(IODiskCommand), (void**)pOutCmd);
}

void IODiskCommand_Put(IODiskCommand* _Nullable cmd)
{
    if (cmd) {
        bool didCache = false;

        mtx_lock(&g_mtx);
        if (g_cache_count < MAX_CACHED_COMMANDS) {
            _queue_add_first(&g_cache, &cmd->u.qe);
            g_cache_count++;
            didCache = true;
        }
        mtx_unlock(&g_mtx);

        if (!didCache) {
            kfree(cmd);
        }
    }
}
