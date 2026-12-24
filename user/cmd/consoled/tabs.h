// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef tabs_h
#define tabs_h

#include <_cmndef.h>
#include <stdint.h>


// Stores tab stop positions in ascending order. A position is in the range
// 0 - INT16_MAX.
struct tabs {
    int16_t* stops;
    int     count;
    int     capacity;
};


int tabs_init(struct tabs* _Nonnull tp, int nstops, int tab_width);
void tabs_deinit(struct tabs* _Nonnull tp);
int tabs_insert(struct tabs* _Nonnull tp, int x);
void tabs_remove(struct tabs* _Nonnull tp, int x);
void tabs_remove_all(struct tabs* _Nonnull tp);
int tabs_next(struct tabs* tp, int x, int width);
int tabs_next_nth(struct tabs* tp, int x, int nth, int width);
int tabs_prev_nth(struct tabs* tp, int x, int nth);

#endif /* tabs_h */
