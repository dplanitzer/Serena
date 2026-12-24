// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef geometry_h
#define geometry_h

#include <stdbool.h>


typedef struct point {
    int x, y;
} point_t;


#define point_make(__x, __y) \
    ((point_t) {(__x), (__y)})

#define point_equals(__a, __b) \
    (((__a).x == (__b).x && (__a).y == (__b).y) ? true : false)


////////////////////////////////////////////////////////////////////////////////


// Left and top are inclusive; right and bottom are exclusive
typedef struct rect {
    int left, top;
    int right, bottom;
} rect_t;


#define rect_make(__left, __top, __right, __bottom) \
    ((rect_t) {(__left), (__top), (__right), (__bottom)})

#define rect_is_empty(__r) \
    ((((__r).right <= (__r).left) || ((__r).bottom <= (__r).top)) ? true : false)

#define rect_equals(__a, __b) \
    (((__a).left == (__b).left && (__a).top == (__b).top && (__a).right == (__b).right && (__a).bottom == (__b).bottom) ? true : false)


// Note that the returned width is limited to INT_MAX
#define rect_width(__r) \
    ((__r).right - (__r).left)

// Note that the returned height is limited to INT_MAX
#define rect_height(__r) \
    ((__r).bottom - (__r).top)

extern rect_t rect_union(rect_t a, rect_t b);
extern rect_t rect_intersection(rect_t a, rect_t b);
extern bool rect_intersects(rect_t a, rect_t b);

#define rect_contains(__r, __x, __y) \
    (((__x) >= (__r).left && (__x) < (__r).right && (__y) >= (__r).top && (__y) < (__r).bottom) ? true : false)

extern point_t point_clamp(point_t p, rect_t r);

#endif /* geometry_h */
