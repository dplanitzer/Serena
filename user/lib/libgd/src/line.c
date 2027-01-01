// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/cmds.h>
#include <ext/math.h>

// Amiga: horizontal and vertical lines are filled rectangles. This is faster than the line
// mode of the blitter and they can have any width. The line mode draws everything else.

// BLTCON0
#define USED    0x0100
#define USEC    0x0200
#define USEA    0x0800

// BLTCON1. In line mode
#define LINE    0x0001
#define AUL     0x0004      // the longer axis goes up or left
#define SUL     0x0008      // the shorter axis goes up or left
#define SUD     0x0010      // x is the longer axis
#define SIGN    0x0040

// The result of this minterm is the destination
#define MINTERM_C   0xaa

// The accumulator of the blitter has 16 bits
#define MAX_DELTA   16383


// Calculates the minterms for planes with a color bit of 0 and planes with a 1: they do the
// same as 'minterm' if B is always 0 or always 1. Returns a mask with the planes that the
// command is able to change.
static uint8_t get_minterms(int minterm, int color, uint8_t* _Nonnull mt)
{
    const int b0 = minterm & 0x30;
    const int b1 = minterm & 0xc0;
    int mask = 0xff;

    mt[0] = (b0 << 2) | b0 | 0x0a;
    mt[1] = b1 | (b1 >> 2) | 0x0a;

    if (mt[0] == MINTERM_C) {
        mask &= color;
    }
    if (mt[1] == MINTERM_C) {
        mask &= ~color;
    }
    return (uint8_t)mask;
}

static void fill_rect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int width, int height, int color, int minterm)
{
    struct gd_cmdbuf* cbp = cmdbuf;
    gd_op_blit_t* op = (gd_op_blit_t*)cbp->next_addr;
    uint8_t mt[2];

    if (minterm == GD_MINTERM_COPY) {
        gdCmdFillRect(cmdbuf, dst, x, y, width, height, color);
        return;
    }

    const uint8_t mask = get_minterms(minterm, color, mt);
    if ((mask & ((struct gd_image*)dst)->planeMask) == 0) {
        return;
    }

    // Change the commands that this records
    gdCmdFillRect(cmdbuf, dst, x, y, width, height, color);
    while ((char*)op < cbp->next_addr) {
        op->bltcon0 = USEC | USED;
        op->planeMask &= mask;
        op->minterm[0] = mt[0];
        op->minterm[1] = mt[1];
        op++;
    }
}

void gdCmdDrawHLine(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int length, const gd_hvline_attrs_t* _Nonnull attrs)
{
    fill_rect(cmdbuf, dst, x, y, length, attrs->lineWidth, attrs->color, attrs->minterm);
}

void gdCmdDrawVLine(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int length, const gd_hvline_attrs_t* _Nonnull attrs)
{
    fill_rect(cmdbuf, dst, x, y, attrs->lineWidth, length, attrs->color, attrs->minterm);
}

void gdCmdDrawRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int width, int height, const gd_hvline_attrs_t* _Nonnull attrs)
{
    const int lw = attrs->lineWidth;
    const int color = attrs->color;
    const int minterm = attrs->minterm;

    if (lw <= 0 || width <= 0 || height <= 0) {
        return;
    }

    // The lines touch each other
    if (lw >= (width + 1) / 2 || lw >= (height + 1) / 2) {
        fill_rect(cmdbuf, dst, x, y, width, height, color, minterm);
        return;
    }

    fill_rect(cmdbuf, dst, x, y, width, lw, color, minterm);
    fill_rect(cmdbuf, dst, x, y + lw, lw, height - 2*lw, color, minterm);
    fill_rect(cmdbuf, dst, x + width - lw, y + lw, lw, height - 2*lw, color, minterm);
    fill_rect(cmdbuf, dst, x, y + height - lw, width, lw, color, minterm);
}


// Calculates which steps along an axis are inside of the image: from 'pFirst' to 'pLast'
static void get_visible_steps(int start, bool is_neg, int size, int* _Nonnull pFirst, int* _Nonnull pLast)
{
    if (is_neg) {
        *pFirst = start - (size - 1);
        *pLast = start;
    }
    else {
        *pFirst = -start;
        *pLast = size - 1 - start;
    }
}

// The line does one step along the longer axis per pixel, and sometimes a step along the
// shorter one. After i steps along the longer axis, this is the number of steps along the
// shorter one:
//
//  m(i) = floor((2 * dmin * i + dmax) / (2 * dmax))
//
// The accumulator of the blitter tells whether the next step includes the shorter axis. This
// is the case if it isn't negative:
//
//  acc(i) = 2 * dmin * (i + 1) - dmax - 2 * dmax * m(i)
//
// So a line is able to start at any of its pixels. That's how it is clipped and split up. The
// lowest bit of the accumulator doesn't exist. This is fine because only the sign matters and
// all changes are even.
void gdCmdDrawLine(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x0, int y0, int x1, int y1, const gd_line_attrs_t* _Nonnull attrs)
{
    const struct gd_image* dp = dst;
    const int max_length = ((struct gd_cmdbuf*)cmdbuf)->pool->max_tile_height;
    uint8_t mt[2];

    // Always draw from top to bottom. So the pixels don't depend on the direction
    if (y0 > y1) {
        int tmp = x0; x0 = x1; x1 = tmp;
        tmp = y0; y0 = y1; y1 = tmp;
    }

    const bool is_left = (x1 < x0);
    const int left = (is_left) ? x1 : x0;
    const int right = (is_left) ? x0 : x1;
    if (right < 0 || left >= dp->width || y1 < 0 || y0 >= dp->height) {
        return;
    }

    const unsigned int udx = (unsigned int)right - (unsigned int)left;
    const unsigned int udy = (unsigned int)y1 - (unsigned int)y0;
    if (udx > MAX_DELTA || udy > MAX_DELTA) {
        return;
    }

    const int dx = (int)udx;
    const int dy = (int)udy;
    if (dx == 0 || dy == 0) {
        fill_rect(cmdbuf, dst, left, y0, dx + 1, dy + 1, attrs->color, attrs->minterm);
        return;
    }

    const uint8_t plane_mask = get_minterms(attrs->minterm, attrs->color, mt) & dp->planeMask;
    if (plane_mask == 0) {
        return;
    }


    // Clip
    const bool is_x_major = (dx >= dy);
    const int dmax = (is_x_major) ? dx : dy;
    const int dmin = (is_x_major) ? dy : dx;
    int first, last, min_first, min_last;

    if (is_x_major) {
        get_visible_steps(x0, is_left, dp->width, &first, &last);
        get_visible_steps(y0, false, dp->height, &min_first, &min_last);
    }
    else {
        get_visible_steps(y0, false, dp->height, &first, &last);
        get_visible_steps(x0, is_left, dp->width, &min_first, &min_last);
    }

    first = __max(first, 0);
    last = __min(last, dmax);
    if (min_first > 0) {
        // The first i with m(i) >= min_first
        const int i = (dmax * (2*min_first - 1) + 2*dmin - 1) / (2*dmin);

        first = __max(first, i);
    }
    if (min_last < dmin) {
        // The last i before m(i) >= min_last + 1
        const int i = (dmax * (2*min_last + 1) + 2*dmin - 1) / (2*dmin) - 1;

        last = __min(last, i);
    }


    // OCS: a blit is at most 1024 pixels long
    const int bpr = (int)dp->bytesPerRow;
    uint16_t octant = 0;

    if (is_x_major) {
        octant = (is_left) ? SUD | AUL : SUD;
    }
    else if (is_left) {
        octant = SUL;
    }

    while (first <= last) {
        const int length = __min(last - first + 1, max_length);
        const int m = (2*dmin * first + dmax) / (2*dmax);
        const int acc = (2*dmin * (first + 1) - dmax - 2*dmax * m) & ~1;
        const int x_steps = (is_x_major) ? first : m;
        const int y_steps = (is_x_major) ? m : first;
        const int x = (is_left) ? x0 - x_steps : x0 + x_steps;
        const int y = y0 + y_steps;
        gd_op_line_t* op = _gdAllocCmd(cmdbuf, GD_OP_LINE, sizeof(gd_op_line_t));

        if (op == NULL) {
            return;
        }

        op->dstImageId = dp->img_d;
        op->pattern = 0xffff;
        op->bltaptl = acc;
        op->dstOffset = y * bpr + ((x >> 4) << 1);
        op->reserved = 0;
        op->bltcon0 = ((x & 15) << 12) | USEA | USEC | USED;
        op->bltcon1 = octant | LINE;
        if (acc < 0) {
            op->bltcon1 |= SIGN;
        }
        op->bltcmod = bpr;
        op->bltbmod = 2*dmin;
        op->bltamod = 2*(dmin - dmax);
        op->bltdmod = bpr;
        op->height = length;
        op->width = 2;
        op->planeMask = plane_mask;
        op->color = attrs->color;
        op->minterm[0] = mt[0];
        op->minterm[1] = mt[1];

        first += length;
    }
}
