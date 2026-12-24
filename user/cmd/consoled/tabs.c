// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "tabs.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>


// Creates a tab stops object with 'nstops' (initial) tab stops assuming a tab with
// of 'tab_width' characters.
int tabs_init(struct tabs* _Nonnull tp, int nstops, int tab_width)
{
    assert(nstops >= 0 && tab_width >= 0 && (nstops == 0 || (nstops - 1) <= INT16_MAX / __max(tab_width, 1)));

    tp->stops = malloc(sizeof(int16_t) * __max(nstops, 1));
    if (tp->stops == NULL) {
        return -1;
    }
    tp->capacity = nstops;
    tp->count = nstops;

    for (int i = 0; i < nstops; i++) {
        tp->stops[i] = i * tab_width;
    }
    return 0;
}

void tabs_deinit(struct tabs* _Nonnull tp)
{
    free(tp->stops);
    tp->stops = NULL;
    tp->count = 0;
    tp->capacity = 0;
}

// Inserts a new tab stop at the absolute X location 'x'. Does nothing if a
// tab stop already exists at this location.
int tabs_insert(struct tabs* _Nonnull tp, int x)
{
    if (x < 0 || x > INT16_MAX) {
        errno = EINVAL;
        return -1;
    }

    // Find the insertion position. A stop past the last one is appended
    int idx = tp->count;
    for (int i = 0; i < tp->count; i++) {
        if (tp->stops[i] >= x) {
            idx = i;
            break;
        }
    }

    if (idx < tp->count && tp->stops[idx] == x) {
        return 0;
    }


    // Insert the new tab stop
    if (tp->count == tp->capacity) {
        const int new_capacity = (tp->capacity > 0) ? tp->capacity * 2 : 8;
        int16_t* new_stops;

        new_stops = realloc(tp->stops, sizeof(int16_t) * new_capacity);
        if (new_stops == NULL) {
            return -1;
        }
        tp->stops = new_stops;
        tp->capacity = new_capacity;
    }

    if (idx < tp->count) {
        memmove(&tp->stops[idx + 1], &tp->stops[idx], (tp->count - idx) * sizeof(int16_t));
    }
    tp->stops[idx] = x;
    tp->count++;

    return 0;
}

// Removes the tab stop at the given position. Does nothing if the position is
// not associated with a tab stop.
void tabs_remove(struct tabs* _Nonnull tp, int x)
{
    int idx = -1;

    for (int i = 0; i < tp->count; i++) {
        if (tp->stops[i] == x) {
            idx = i;
            break;
        }
    }

    if (idx >= 0) {
        memmove(&tp->stops[idx], &tp->stops[idx + 1], (tp->count - 1 - idx) * sizeof(int16_t));
        tp->count--;
    }
}

// Removes all tab stops.
void tabs_remove_all(struct tabs* _Nonnull tp)
{
    tp->count = 0;
}

// Returns the tab stop following the position 'x'. 'width' - 1 is returned
// if no more tab stop is available.
int tabs_next(struct tabs* tp, int x, int width)
{
    for (int i = 0; i < tp->count; i++) {
        if (tp->stops[i] > x) {
            return tp->stops[i];
        }
    }

    return __max(width - 1, 0);
}

// Returns the nth tab stop following the position 'x'. 'width' - 1 is
// returned if no more tab stop is available.
int tabs_next_nth(struct tabs* tp, int x, int nth, int width)
{
    for (int i = 0; i < tp->count; i++) {
        if (tp->stops[i] > x) {
            const int idx = i + (nth - 1);

            return (idx < tp->count) ? tp->stops[idx] : __max(width - 1, 0);
        }
    }

    return __max(width - 1, 0);
}

// Returns the 'nth' previous tab stop. 0 is returned if no more tab stops are
// available.
int tabs_prev_nth(struct tabs* tp, int x, int nth)
{
    for (int i = tp->count - 1; i >= 0; i--) {
        if (tp->stops[i] < x) {
            const int idx = i - (__max(nth, 1) - 1);

            return (idx >= 0) ? tp->stops[idx] : 0;
        }
    }

    return 0;
}
