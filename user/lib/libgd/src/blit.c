// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/cmds.h>
#include <ext/math.h>

// Amiga: everything in this file is specific to the blitter. It translates rectangles to
// the register values of the blitter.
//
// Channel A is never used to read from memory, except for aligned copies. It supplies
// 0xffff instead and the first and last word masks turn this into a mask that selects the
// pixels inside of the rectangle. Channel B reads the source and channel C the destination.

// BLTCON0
#define USED    0x0100
#define USEC    0x0200
#define USEB    0x0400
#define USEA    0x0800

// BLTCON1
#define DESC    0x0002

// D = A
#define MINTERM_A       0xf0

// A rectangle is split up if it is bigger than this. The blitter of the original chipset
// is able to do 64 words x 1024 rows. A copy may need one word more than the rectangle is
// wide.
#define MAX_TILE_WORDS  63
#define MAX_TILE_HEIGHT 1024


#define first_mask(__x) \
((uint16_t)(0xffff >> ((__x) & 15)))

#define last_mask(__x) \
((uint16_t)(0xffff << (15 - ((__x) & 15))))


// Clips one dimension of a rectangle. 'a' and 'b' are the positions in two images with
// the sizes 'a_size' and 'b_size'. Returns false if nothing is left.
static bool clip(int* _Nonnull a, int a_size, int* _Nonnull b, int b_size, int* _Nonnull len)
{
    if (*len <= 0 || *a >= a_size || *b >= b_size) {
        return false;
    }

    const int lo = __min(*a, *b);
    if (lo < 0) {
        if (lo <= -*len) {
            return false;
        }
        *len += lo;
        *a -= lo;
        *b -= lo;
    }

    *len = __min(*len, a_size - *a);
    *len = __min(*len, b_size - *b);
    return *len > 0;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Fill
////////////////////////////////////////////////////////////////////////////////

// Fills a rectangle that is too big for a single blit
static void fill_tiles(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int width, int height, int color)
{
    for (int ty = y; ty < y + height; ty += MAX_TILE_HEIGHT) {
        const int th = __min(y + height - ty, MAX_TILE_HEIGHT);
        int tx = x;

        while (tx < x + width) {
            // All tiles except the first one start at a word boundary
            const int tx_end = __min(((tx >> 4) + MAX_TILE_WORDS) << 4, x + width);

            gdCmdFillRect(cmdbuf, dst, tx, ty, tx_end - tx, th, color);
            tx = tx_end;
        }
    }
}

// Applications call this a lot for small rectangles and recording takes longer than the
// blit itself on a slow machine. That's why this does as much as possible on its own.
void gdCmdFillRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int x, int y, int width, int height, int color)
{
    const struct gd_image* dp = dst;
    struct gd_cmdbuf* cbp = cmdbuf;

    // Clip
    if (width <= 0 || height <= 0 || x >= dp->width || y >= dp->height) {
        return;
    }
    if (x < 0) {
        width += x;
        x = 0;
    }
    if (y < 0) {
        height += y;
        y = 0;
    }
    if (width > dp->width - x) {
        width = dp->width - x;
    }
    if (height > dp->height - y) {
        height = dp->height - y;
    }
    if (width <= 0 || height <= 0 || dp->planeMask == 0) {
        return;
    }


    const int last_x = x + width - 1;
    const int first = x >> 4;
    const int nwords = (last_x >> 4) - first + 1;

    if (nwords > MAX_TILE_WORDS || height > MAX_TILE_HEIGHT) {
        fill_tiles(cmdbuf, dst, x, y, width, height, color);
        return;
    }


    // Same as _gdAllocCmd()
    gd_op_blit_t* op = (gd_op_blit_t*)cbp->next_addr;
    if (cbp->overflowed || (size_t)(cbp->end_addr - cbp->next_addr) < sizeof(gd_op_blit_t) + sizeof(gd_op_t)) {
        // Marks the buffer as overflowed
        (void)_gdAllocCmd(cbp, GD_OP_BLIT, sizeof(gd_op_blit_t));
        return;
    }
    cbp->next_addr = (char*)(op + 1);


    const int bpr = (int)dp->bytesPerRow;
    const uint16_t l_mask = first_mask(x);
    const uint16_t r_mask = last_mask(last_x);

    op->op.opcode = GD_OP_BLIT;
    op->op.size = sizeof(gd_op_blit_t);
    op->dstImageId = dp->img_d;
    op->srcImageId = 0;
    op->dstOffset = y * bpr + (first << 1);
    op->srcOffset = 0;
    if (l_mask == 0xffff && r_mask == 0xffff) {
        // No need to read the destination
        op->bltcon0 = USED;
        op->minterm[0] = 0x00;
        op->minterm[1] = 0xff;
    }
    else {
        // Inside of the rectangle: 0 or 1. Outside: C
        op->bltcon0 = USEC | USED;
        op->minterm[0] = 0x0a;
        op->minterm[1] = 0xfa;
    }
    op->bltcon1 = 0;
    op->bltafwm = l_mask;
    op->bltalwm = r_mask;
    op->dstModulo = bpr - (nwords << 1);
    op->srcModulo = 0;
    op->bltsize = ((height & 1023) << 6) | nwords;
    op->planeMask = dp->planeMask;
    op->color = color;
    op->reserved = 0;
}

void gdCmdClearPixels(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst)
{
    // Includes the unused bits at the end of a row. So there is no need to read the
    // destination, no matter how wide the image is
    struct gd_image img = *(struct gd_image*)dst;

    img.width = (int)img.bytesPerRow << 3;
    gdCmdFillRect(cmdbuf, &img, 0, 0, img.width, img.height, 0);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Copy
////////////////////////////////////////////////////////////////////////////////

// The order in which the blitter goes through the words of a row, or through the rows
#define ORDER_ANY       0
#define ORDER_FORWARD   1   // left to right, top to bottom
#define ORDER_BACKWARD  2

typedef struct copy {
    gd_cmdbuf_t _Nonnull            cmdbuf;
    const struct gd_image* _Nonnull dst;
    const struct gd_image* _Nonnull src;
    uint8_t                         minterm;
    int8_t                          x_order;
    int8_t                          y_order;
} copy_t;


// Copies at most MAX_TILE_WORDS x MAX_TILE_HEIGHT pixels with a single blit.
//
// The shifter moves the pixels to the right in ascending mode and to the left in
// descending mode. Two cases:
// 1. The first destination word gets all its pixels from the first source word. The mask
//    isn't shifted, it describes the destination.
// 2. It needs pixels from the next source word too. The blit starts one destination word
//    earlier. This extra word is read and written back unchanged because its mask is 0.
//    Now the mask of the first real destination word would be needed in the second word of
//    the blit. That's why the mask describes the source and is shifted like the source.
//    This doesn't work if the source doesn't have one word more than the destination. We
//    split the rectangle up in this case.
//
// The blitter is a pipeline: it reads the first word of a row before it has written the
// last word of the previous row. The extra word may be the last word of the previous row
// or the first word of the next row. So the blitter must process the rows in an order in
// which the extra word comes before the row that it belongs to. The order of the rows
// doesn't depend on the order of the words, because the modulo may be negative.
static void copy_tile(const copy_t* _Nonnull cp, int dx, int dy, int sx, int sy, int width, int height)
{
    const int dst_l = dx & 15, dst_r = (dx + width - 1) & 15;
    const int src_l = sx & 15, src_r = (sx + width - 1) & 15;
    const int first = dx >> 4, last = (dx + width - 1) >> 4;
    const bool needs_extra_asc = src_l > dst_l;
    const bool needs_extra_desc = src_r < dst_r;
    int nwords = last - first + 1;
    bool is_desc, is_bottom_up;

    // Pick the order of the words
    if (cp->x_order != ORDER_ANY) {
        is_desc = (cp->x_order == ORDER_BACKWARD);
    }
    else if (needs_extra_asc && needs_extra_desc) {
        // See below for how this has to match the order of the rows
        is_desc = (cp->y_order != ORDER_BACKWARD);
    }
    else {
        is_desc = needs_extra_asc;
    }
    const bool needs_extra = (is_desc) ? needs_extra_desc : needs_extra_asc;


    // Pick the order of the rows. At least one of the two orders is always ours to choose:
    // the order of the words only matters if the rows don't move, and then the order of
    // the rows doesn't matter
    if (cp->y_order != ORDER_ANY) {
        is_bottom_up = (cp->y_order == ORDER_BACKWARD);
    }
    else {
        is_bottom_up = (needs_extra && !is_desc);
    }


    const bool is_src_mask = needs_extra_asc && needs_extra_desc;
    if (needs_extra && !is_src_mask && nwords > 1) {
        // Make one side of both parts word aligned. This turns the big part into one that
        // works with a source mask and the other part is just a single word
        if (is_desc) {
            const int w = 16 - dst_l;

            copy_tile(cp, dx + w, dy, sx + w, sy, width - w, height);
            copy_tile(cp, dx, dy, sx, sy, w, height);
        }
        else {
            const int w = (last << 4) - dx;

            copy_tile(cp, dx, dy, sx, sy, w, height);
            copy_tile(cp, dx + w, dy, sx + w, sy, width - w, height);
        }
        return;
    }


    gd_op_blit_t* op = _gdAllocCmd(cp->cmdbuf, GD_OP_BLIT, sizeof(gd_op_blit_t));
    if (op == NULL) {
        return;
    }


    const int shift = ((is_desc) ? sx - dx : dx - sx) & 15;
    uint16_t l_mask = first_mask((is_src_mask && needs_extra) ? sx : dx);
    uint16_t r_mask = last_mask((is_src_mask && needs_extra) ? sx + width - 1 : dx + width - 1);
    int dst_word, src_word;

    // The source word that is read together with the first destination word. The results of
    // the divisions are exact
    if (is_desc) {
        dst_word = last;
        src_word = ((last << 4) + sx - dx - shift) >> 4;
    }
    else {
        dst_word = first;
        src_word = ((first << 4) + sx - dx + shift) >> 4;
    }

    if (needs_extra) {
        dst_word += (is_desc) ? 1 : -1;
        src_word += (is_desc) ? 1 : -1;

        if (!is_src_mask) {
            // A single destination word. It is the last word of the blit
            l_mask &= r_mask;
            r_mask = l_mask;
            if (is_desc) {
                r_mask = 0;
            }
            else {
                l_mask = 0;
            }
        }
        nwords++;
    }


    const int dst_bpr = (int)cp->dst->bytesPerRow;
    const int src_bpr = (int)cp->src->bytesPerRow;
    const int row = (is_bottom_up) ? height - 1 : 0;
    const bool is_reverse = (is_desc != is_bottom_up);  // pointers go through the rows and words in opposite directions

    op->dstImageId = cp->dst->img_d;
    op->srcImageId = cp->src->img_d;
    op->dstOffset = (dy + row) * dst_bpr + dst_word * 2;
    op->srcOffset = (sy + row) * src_bpr + src_word * 2;
    op->dstModulo = ((is_reverse) ? -dst_bpr : dst_bpr) - nwords * 2;
    op->srcModulo = ((is_reverse) ? -src_bpr : src_bpr) - nwords * 2;
    op->bltafwm = (is_desc) ? r_mask : l_mask;
    op->bltalwm = (is_desc) ? l_mask : r_mask;
    op->bltsize = ((height & 1023) << 6) | (nwords & 63);
    op->planeMask = cp->dst->planeMask & cp->src->planeMask;
    op->color = 0;
    op->minterm[1] = 0;     // not used because the color is 0
    op->reserved = 0;

    if (cp->minterm == GD_MINTERM_COPY && shift == 0 && l_mask == 0xffff && r_mask == 0xffff) {
        // No need to read the destination
        op->bltcon0 = USEA | USED;
        op->minterm[0] = MINTERM_A;
    }
    else {
        op->bltcon0 = USEB | USEC | USED;
        op->minterm[0] = cp->minterm;
        if (is_src_mask && needs_extra) {
            op->bltcon0 |= shift << 12;
        }
    }
    op->bltcon1 = (shift << 12) | ((is_desc) ? DESC : 0);
}

void gdCmdCopyRect(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull dst, int dx, int dy, gd_image_t _Nonnull src, int sx, int sy, int width, int height, int minterm)
{
    copy_t c;

    c.cmdbuf = cmdbuf;
    c.dst = dst;
    c.src = src;
    c.minterm = minterm;
    c.x_order = ORDER_ANY;
    c.y_order = ORDER_ANY;

    if (c.dst->planeMask == 0 || c.src->planeMask == 0
        || !clip(&dx, c.dst->width, &sx, c.src->width, &width)
        || !clip(&dy, c.dst->height, &sy, c.src->height, &height)) {
        return;
    }


    // Don't overwrite pixels of the source before they have been copied
    const bool is_overlapping = (c.dst->img_d == c.src->img_d
        && dx < sx + width && sx < dx + width
        && dy < sy + height && sy < dy + height);

    if (is_overlapping) {
        if (dy == sy) {
            c.x_order = (dx > sx) ? ORDER_BACKWARD : ORDER_FORWARD;
        }
        else {
            c.y_order = (dy > sy) ? ORDER_BACKWARD : ORDER_FORWARD;
        }
    }


    // Go through the tiles in the same way: bottom up if the pixels move down and right to
    // left if they move to the right
    const bool is_down = (is_overlapping && dy > sy);
    const bool is_right = (is_overlapping && dx > sx);
    int y = (is_down) ? height : 0;
    int rows_left = height;

    while (rows_left > 0) {
        const int th = __min(rows_left, MAX_TILE_HEIGHT);
        int x = (is_right) ? width : 0;
        int cols_left = width;

        if (is_down) {
            y -= th;
        }

        while (cols_left > 0) {
            int tw;

            // All tiles start and end at a word boundary of the destination, except for
            // the left and right side of the rectangle
            if (is_right) {
                const int last = (dx + x - 1) >> 4;

                tw = __min(dx + x - ((last - MAX_TILE_WORDS + 1) << 4), cols_left);
                x -= tw;
            }
            else {
                const int first = (dx + x) >> 4;

                tw = __min(((first + MAX_TILE_WORDS) << 4) - (dx + x), cols_left);
            }

            copy_tile(&c, dx + x, dy + y, sx + x, sy + y, tw, th);

            if (!is_right) {
                x += tw;
            }
            cols_left -= tw;
        }

        if (!is_down) {
            y += th;
        }
        rows_left -= th;
    }
}
