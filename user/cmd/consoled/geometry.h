// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef Geometry_h
#define Geometry_h

#include <stdbool.h>


typedef struct Point {
    int x, y;
} Point;


#define Point_Make(__x, __y) \
    ((Point) {(__x), (__y)})

#define Point_Equals(__a, __b) \
    (((__a).x == (__b).x && (__a).y == (__b).y) ? true : false)


////////////////////////////////////////////////////////////////////////////////


// Left and top are inclusive; right and bottom are exclusive
typedef struct Rect {
    int left, top;
    int right, bottom;
} Rect;


#define Rect_Make(__left, __top, __right, __bottom) \
    ((Rect) {(__left), (__top), (__right), (__bottom)})

#define Rect_IsEmpty(__r) \
    ((((__r).right <= (__r).left) || ((__r).bottom <= (__r).top)) ? true : false)

#define Rect_Equals(__a, __b) \
    (((__a).left == (__b).left && (__a).top == (__b).top && (__a).right == (__b).right && (__a).bottom == (__b).bottom) ? true : false)


// Note that the returned width is limited to INT_MAX
#define Rect_GetWidth(__r) \
    ((__r).right - (__r).left)

// Note that the returned height is limited to INT_MAX
#define Rect_GetHeight(__r) \
    ((__r).bottom - (__r).top)

extern Rect Rect_Union(Rect a, Rect b);
extern Rect Rect_Intersection(Rect a, Rect b);
extern bool Rect_IntersectsRect(Rect a, Rect b);

#define Rect_Contains(__r, __x, __y) \
    (((__x) >= (__r).left && (__x) < (__r).right && (__y) >= (__r).top && (__y) < (__r).bottom) ? true : false)

extern Point Point_ClampedToRect(Point p, Rect r);

#endif /* Geometry_h */
