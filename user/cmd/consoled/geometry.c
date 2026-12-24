// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "geometry.h"
#include <ext/math.h>


rect_t rect_union(rect_t a, rect_t b)
{
    rect_t r;

    r.left = __min(a.left, b.left);
    r.top = __min(a.top, b.top);
    r.right = __max(a.right, b.right);
    r.bottom = __max(a.bottom, b.bottom);
    return r;
}

rect_t rect_intersection(rect_t a, rect_t b)
{
    rect_t r;

    r.left = __max(a.left, b.left);
    r.top = __max(a.top, b.top);
    r.right = __min(a.right, b.right);
    r.bottom = __min(a.bottom, b.bottom);
    return r;
}

bool rect_intersects(rect_t a, rect_t b)
{
    const int x0 = __max(a.left, b.left);
    const int y0 = __max(a.top, b.top);
    const int x1 = __min(a.right, b.right);
    const int y1 = __min(a.bottom, b.bottom);
    
    return (x1 - x0) > 0 && (y1 - y0) > 0;
}

point_t point_clamp(point_t p, rect_t r)
{
    point_t rp;
    
    rp.x = __min(__max(p.x, r.left), r.right);
    rp.y = __min(__max(p.y, r.top), r.bottom);    
    return rp;
}
