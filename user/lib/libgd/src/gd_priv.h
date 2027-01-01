// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_PRIV_H
#define _GD_PRIV_H 1

#include <gd/types.h>
#include <stdbool.h>
#include <kpi/gd_core.h>
#include <serena/fd.h>

struct gd_device {
    int fd;
};


struct gd_image {
    int dev_d;
    int img_d;
};


struct gd_sprite {
    int dev_d;
    int sprite_d;
};


struct gd_cmdbuf {
    struct gd_cmdpool* _Nonnull pool;
    int                         index;          // index in the pool
    size_t                      size;
    char* _Nullable             base_addr;      // first byte in the command buffer. NULL if the command buffer isn't acquired
    char* _Nullable             end_addr;       // first byte after end of command buffer
    char* _Nullable             next_addr;      // where to lay down the next command
    bool                        overflowed;     // true if a command did not fit into the buffer since the last gdCmdBegin()
};


struct gd_cmdpool {
    int                 dev_d;
    int                 pool_d;
    struct gd_cmdbuf    cmdbuf[1];      // one entry per command buffer
};

#endif /* _GD_PRIV_H */
