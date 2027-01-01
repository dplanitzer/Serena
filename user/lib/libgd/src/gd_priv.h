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

struct gd_image {
    int     dev_d;
    int     img_d;
    int     width;
    int     height;
    size_t  bytesPerRow;
    size_t  planeCount;     // 0 -> drawing commands don't support this image
    uint8_t planeMask;      // one bit per plane
};


struct gd_device {
    int                     fd;
    gd_blit_constraints_t   blit_cons;
    struct gd_image         front_buffer;
    struct gd_image         back_buffer;    // 'img_d' is 0 if there is none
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
    int                 max_tile_words;     // rectangles that are bigger than this need more than one blit
    int                 max_tile_height;
    struct gd_cmdbuf    cmdbuf[1];      // one entry per command buffer
};

// Updates the image objects of the front and back buffer. Has to be called after the display
// mode has changed.
extern void _gdUpdateFramebuffers(struct gd_device* _Nonnull dp);

// Reserves 'size' bytes for a command in the command buffer, writes the command
// header and returns a pointer to the command. 'size' must be a multiple of 4.
// Space for the end command is always kept free. Returns NULL, marks the buffer as
// overflowed and sets errno to ENOSPC if the command does not fit.
extern void* _Nullable _gdAllocCmd(struct gd_cmdbuf* _Nonnull cbp, int opcode, size_t size);

#endif /* _GD_PRIV_H */
