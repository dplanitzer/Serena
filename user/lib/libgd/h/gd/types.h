// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_TYPES_H
#define _GD_TYPES_H 1

#include <kpi/gd_types.h>

typedef void* gd_cmdbuf_t;
typedef void* gd_cmdpool_t;
typedef void* gd_device_t;
typedef void* gd_image_t;
typedef void* gd_sprite_t;


// How to draw horizontal lines, vertical lines and rectangle outlines
typedef struct gd_hvline_attrs {
    int     color;          // color index
    int     lineWidth;      // in pixels. Nothing is drawn if this is less than 1
    int     minterm;        // GD_MINTERM_XXX. S is the color
} gd_hvline_attrs_t;

// How to draw all other lines. They are always one pixel wide
typedef struct gd_line_attrs {
    int     color;          // color index
    int     minterm;        // GD_MINTERM_XXX. S is the color
} gd_line_attrs_t;

#endif /* _GD_TYPES_H */
