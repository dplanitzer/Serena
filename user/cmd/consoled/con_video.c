// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "console_priv.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>
#include <ext/stdio.h>
#include <gd/display.h>
#include <serena/clock.h>

// The text cursor covers a character. All fonts have the same size. The image is as big as
// a character and thus big enough for all display modes. At most 16 pixels wide, because
// this is the limit for sprites on OCS/ECS.
#define CURSOR_WIDTH        font_width(&font_vt100_us)
#define CURSOR_HEIGHT       font_height(&font_vt100_us)
#define MAX_CURSOR_HEIGHT   16

// Longest run of characters that is drawn in one go. Limits the stack usage
#define MAX_RUN_LENGTH      40

static const gd_rgb32_t g_ansi_colors[ANSI_COLOR_COUNT] = {
    0xff000000,     // Black
    0xffff0000,     // Red
    0xff00ff00,     // Green
    0xffffff00,     // Yellow
    0xff0000ff,     // Blue
    0xffff00ff,     // Magenta
    0xff00ffff,     // Cyan
    0xffffffff,     // White
};


// Visual bell: how long the flash lasts and how long new bells are ignored after it
// has ended. This limits the bell to two flashes per second. Don't make it faster and
// don't use a bright color: quickly flashing screens are dangerous for people with
// photosensitive epilepsy.
#define BELL_FLASH_MS   100
#define BELL_PAUSE_MS   400

static const gd_rgb32_t g_bell_color = 0xff606060;

// Sprite colors: entry 16 is transparent and 17 - 19 belong to the mouse cursor (sprite
// 0). The entries 21 - 23 belong to the text cursor (sprite 2)
#define MOUSE_CLUT_IDX      16
#define MOUSE_CLUT_COUNT    4
#define CURSOR_CLUT_IDX     20
#define CURSOR_CLUT_COUNT   4

static const gd_rgb32_t g_mouse_colors[MOUSE_CLUT_COUNT] = {
    0xff000000,
    0xffffffff,
    0xff000000,
    0xff000000
};


// Starts recording commands. Returns NULL on failure.
static gd_cmdbuf_t _Nullable con_begin_cmds(struct con* _Nonnull cp)
{
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(cp->cmdpool, 0);

    if (cb) {
        gdCmdBegin(cb);
    }
    return cb;
}

// Submits the recorded commands.
static int con_end_cmds(struct con* _Nonnull cp, gd_cmdbuf_t _Nonnull cb)
{
    gdCmdEnd(cb);

    if (gdSubmitCommandBuffer(cb, GD_VBL_QUEUE) != 0) {
        // We would run out of command buffers otherwise
        gdReleaseCommandBuffer(cb);
        return -1;
    }
    return 0;
}

// Draws the image of the text cursor: a block that covers a character. The pixels of a
// sprite may be bigger than the pixels of the screen. How much bigger depends on the display
// mode. So this has to be done again after the display mode has changed.
static int con_draw_cursor_image(struct con* _Nonnull cp)
{
    uint16_t block[MAX_CURSOR_HEIGHT], blank[MAX_CURSOR_HEIGHT];
    const void* planes[2];
    gd_sprite_constraints_t cons;

    if (gdGetSpriteConstraints(cp->dev, &cons) != 0) {
        return -1;
    }

    const int width = CURSOR_WIDTH >> cons.xShift;
    const int height = CURSOR_HEIGHT >> cons.yShift;

    for (int y = 0; y < CURSOR_HEIGHT; y++) {
        block[y] = (y < height) ? (uint16_t)(0xffff << (16 - width)) : 0;
        blank[y] = 0;
    }
    planes[0] = block;
    planes[1] = blank;

    return gdWritePixels(cp->cursor_image, planes, sizeof(uint16_t), GD_COLOR_INDEX2);
}

// Maps the framebuffer. Double buffering is only meant for an application that takes over the
// screen. It decides what is in the two buffers. So we don't map them and nothing is drawn:
// the number of planes is 0.
static int con_map_framebuffer(struct con* _Nonnull cp)
{
    memset(&cp->pixels, 0, sizeof(cp->pixels));
    if (gdGetBackBufferImage(cp->dev)) {
        return 0;
    }

    cp->framebuffer = gdGetFrontBufferImage(cp->dev);
    if (gdMapImage(cp->framebuffer, GD_MAP_RW, &cp->pixels) != 0) {
        cp->framebuffer = NULL;
        return -1;
    }
    return 0;
}

static void con_unmap_framebuffer(struct con* _Nonnull cp)
{
    if (cp->framebuffer) {
        gdUnmapImage(cp->framebuffer);
        cp->framebuffer = NULL;
    }
}

// Initializes the video subsystem. The caller releases the resources acquired so
// far with con_deinit_video() if this fails.
int con_init_video(struct con* _Nonnull cp)
{
    gd_display_mode_t dpy_mode;

    cp->dev = gdCreateMainDevice();
    if (cp->dev == NULL) {
        return -1;
    }

    cp->cmdpool = gdCreateCommandBufferPool(cp->dev, 2, 128, GD_POOL_PREALLOCATE);
    if (cp->cmdpool == NULL) {
        return -1;
    }


    // Get the screen buffer information
    if (gdGetDisplayInfo(cp->dev, GD_DISPLAY_MODE, &dpy_mode) != 0) {
        return -1;
    }
    cp->pixels_width = dpy_mode.width;
    cp->pixels_height = dpy_mode.height;
    cp->refresh_rate = dpy_mode.refreshRate;
    cp->initial_mode = dpy_mode;


    // An application may have left double buffering on when the previous consoled terminated.
    // Nothing would be visible
    if (gdGetBackBufferImage(cp->dev) && gdDisplayMode(cp->dev, &dpy_mode, NULL, GD_APPLY) != 0) {
        return -1;
    }


    // Map the framebuffer
    if (con_map_framebuffer(cp) != 0) {
        return -1;
    }


    // We don't know what is on the screen
    cp->line_planes = malloc(cp->pixels_height >> 3);
    if (cp->line_planes == NULL) {
        return -1;
    }
    memset(cp->line_planes, 0xff, cp->pixels_height >> 3);


    // Allocate the text cursor (sprite)
    cp->cursor_sprite = gdAcquireSprite(cp->dev, 2);
    if (cp->cursor_sprite == NULL) {
        return -1;
    }

    assert(CURSOR_WIDTH <= 16 && CURSOR_HEIGHT <= MAX_CURSOR_HEIGHT);
    cp->cursor_image = gdCreateImage(cp->dev, CURSOR_WIDTH, CURSOR_HEIGHT, GD_RGB_SPRITE_2);
    if (cp->cursor_image == NULL || con_draw_cursor_image(cp) != 0) {
        return -1;
    }

    gd_cmdbuf_t cb = con_begin_cmds(cp);
    if (cb == NULL) {
        return -1;
    }
    gdCmdShowSprite(cb, cp->cursor_sprite, false);
    gdCmdBindSpriteImage(cb, cp->cursor_sprite, cp->cursor_image);

    // Someone else may have changed the colors. con_update_display() sets the other ones
    gdCmdClut(cb, MOUSE_CLUT_IDX, MOUSE_CLUT_COUNT, g_mouse_colors);

    return con_end_cmds(cp, cb);
}

// Deinitializes the video output subsystem. Releases only the resources that
// con_init_video() was able to acquire.
void con_deinit_video(struct con* _Nonnull cp)
{
    gdReleaseSprite(cp->cursor_sprite);
    gdDestroyImage(cp->cursor_image);
    con_unmap_framebuffer(cp);
    gdDestroyCommandBufferPool(cp->cmdpool);
    gdDestroyDevice(cp->dev);
    free(cp->line_planes);

    cp->cursor_sprite = NULL;
    cp->cursor_image = NULL;
    cp->cmdpool = NULL;
    cp->dev = NULL;
    cp->line_planes = NULL;
}

// Looks up a display mode. Returns false if it doesn't exist.
static bool con_find_mode(struct con* _Nonnull cp, int width, int height, gd_pixfmt_t format, gd_display_mode_t* _Nonnull mode)
{
    for (int i = 0; gdEnumDisplayModes(cp->dev, i, mode); i++) {
        if (mode->width == width && mode->height == height && mode->pixelFormat == format) {
            return true;
        }
    }
    return false;
}

int con_switch_video(struct con* _Nonnull cp, int width, int height, gd_pixfmt_t format, bool is_double_buffered)
{
    gd_display_params_t params = {0};
    gd_display_mode_t mode;

    if (width == 0) {
        mode = cp->initial_mode;
    }
    else if (!con_find_mode(cp, width, height, format, &mode)) {
        errno = ENOTSUP;
        return -1;
    }


    uint8_t* line_planes = calloc(mode.height >> 3, 1);
    if (line_planes == NULL) {
        return -1;
    }


    // The display mode can't change while the framebuffer is mapped
    con_unmap_framebuffer(cp);

    if (is_double_buffered) {
        params.capabilities = GD_CAP_DOUBLE_BUFFERED;
    }
    const int r = gdDisplayMode(cp->dev, &mode, &params, GD_APPLY);
    const int err = errno;

    // We always need a framebuffer: the new one or the old one
    if (con_map_framebuffer(cp) != 0) {
        // Someone else has mapped it. systemd starts us again
        fiprintf(stderr, "consoled: lost the framebuffer: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    if (r != 0) {
        free(line_planes);
        errno = err;
        return -1;
    }


    cp->pixels_width = mode.width;
    cp->pixels_height = mode.height;
    cp->refresh_rate = mode.refreshRate;

    // The driver has cleared the new framebuffer
    free(cp->line_planes);
    cp->line_planes = line_planes;

    // The worst that can happen is that the cursor has the wrong size
    (void)con_draw_cursor_image(cp);

    // The position of the cursor depends on the display mode, and someone else may have
    // changed the colors
    cp->flags.is_display_valid = false;

    return 0;
}


// Returns the RGB color that is currently shown for the color 'idx'.
static gd_rgb32_t con_get_rgb(struct con* _Nonnull cp, int idx)
{
    if (cp->flags.is_reverse_screen) {
        if (idx == DEFAULT_FG_COLOR_INDEX) {
            idx = DEFAULT_BG_COLOR_INDEX;
        }
        else if (idx == DEFAULT_BG_COLOR_INDEX) {
            idx = DEFAULT_FG_COLOR_INDEX;
        }
    }
    return g_ansi_colors[idx];
}

// Swaps the colors in the CLUT. This is fast and the framebuffer doesn't change. Note
// that this affects all cells with these colors, no matter whether an application has
// selected the colors explicitly.
void con_set_reverse_screen(struct con* _Nonnull cp, bool on)
{
    cp->flags.is_reverse_screen = on;
}

// Sets the console's foreground color to the given color. The text cursor has this color too
void con_set_fg_color(struct con* _Nonnull cp, color_t color)
{
    assert(color.tag == COLOR_TYPE_INDEX);
    cp->fg_color = color;
}

// Sets the console's background color to the given color
void con_set_bg_color(struct con* _Nonnull cp, color_t color)
{
    assert(color.tag == COLOR_TYPE_INDEX);
    cp->bg_color = color;
}


bool con_is_cursor_blinking(struct con* _Nonnull cp)
{
    return (cp->flags.is_cursor_visible && cp->flags.is_cursor_blinker_on) ? true : false;
}

// Changes the color of the CLUT entry that is used for the default background. This
// is fast and doesn't touch the framebuffer. So output can go on during the flash.
void con_bell(struct con* _Nonnull cp)
{
    nanotime_t now, duration;

    if (cp->flags.is_bell_on) {
        return;
    }

    clock_time(CLOCK_MONOTONIC, &now);
    if (nanotime_lt(&now, &cp->bell_next_time)) {
        return;
    }

    nanotime_from_ms(&duration, BELL_FLASH_MS);
    nanotime_add(&cp->bell_off_time, &now, &duration);
    cp->flags.is_bell_on = true;
}

bool con_get_bell_deadline(struct con* _Nonnull cp, nanotime_t* _Nonnull deadline)
{
    if (cp->flags.is_bell_on) {
        *deadline = cp->bell_off_time;
        return true;
    }
    else {
        return false;
    }
}

void con_update_bell(struct con* _Nonnull cp)
{
    nanotime_t now, duration;

    if (!cp->flags.is_bell_on) {
        return;
    }

    clock_time(CLOCK_MONOTONIC, &now);
    if (nanotime_ge(&now, &cp->bell_off_time)) {
        nanotime_from_ms(&duration, BELL_PAUSE_MS);
        nanotime_add(&cp->bell_next_time, &now, &duration);
        cp->flags.is_bell_on = false;
    }
}

void con_blink_cursor(struct con* _Nonnull cp)
{
    if (con_is_cursor_blinking(cp)) {
        cp->flags.is_cursor_on = !cp->flags.is_cursor_on;
    }
}


void con_get_frame_interval(struct con* _Nonnull cp, nanotime_t* _Nonnull interval)
{
    nanotime_from_us(interval, 1000000 / cp->refresh_rate);
}

// Brings the colors and the text cursor on the screen up to date. Everything else only
// changes the state of the console.
int con_update_display(struct con* _Nonnull cp)
{
    struct display_state ds;
    const struct display_state* old = &cp->display;
    const bool is_valid = cp->flags.is_display_valid;

    // What should be on the screen?
    for (int i = 0; i < ANSI_COLOR_COUNT; i++) {
        ds.clut[i] = con_get_rgb(cp, i);
    }
    if (cp->flags.is_bell_on) {
        ds.clut[0] = g_bell_color;
    }
    ds.cursor_color = con_get_rgb(cp, cp->fg_color.u.index);
    ds.cursor_x = cp->x;
    ds.cursor_y = cp->y;
    ds.is_cursor_on = cp->flags.is_cursor_on;

    // A hidden cursor doesn't have to move
    if (!ds.is_cursor_on && is_valid) {
        ds.cursor_x = old->cursor_x;
        ds.cursor_y = old->cursor_y;
    }


    // Find the differences
    const bool has_clut = !is_valid || memcmp(ds.clut, old->clut, sizeof(ds.clut)) != 0;
    const bool has_color = !is_valid || ds.cursor_color != old->cursor_color;
    const bool has_position = !is_valid || ds.cursor_x != old->cursor_x || ds.cursor_y != old->cursor_y;
    const bool has_visibility = !is_valid || ds.is_cursor_on != old->is_cursor_on;

    if (!has_clut && !has_color && !has_position && !has_visibility) {
        return 0;
    }


    gd_cmdbuf_t cb = con_begin_cmds(cp);
    if (cb == NULL) {
        return -1;
    }
    if (has_clut) {
        gdCmdClut(cb, 0, ANSI_COLOR_COUNT, ds.clut);
    }
    if (has_color) {
        gd_rgb32_t clr[CURSOR_CLUT_COUNT];

        clr[0] = 0xff000000;
        clr[1] = ds.cursor_color;
        clr[2] = ds.cursor_color;
        clr[3] = ds.cursor_color;
        gdCmdClut(cb, CURSOR_CLUT_IDX, CURSOR_CLUT_COUNT, clr);
    }
    if (has_position) {
        gdCmdMoveSprite(cb, cp->cursor_sprite, ds.cursor_x * cp->char_width, ds.cursor_y * cp->line_height);
    }
    if (has_visibility) {
        gdCmdShowSprite(cb, cp->cursor_sprite, ds.is_cursor_on);
    }
    if (con_end_cmds(cp, cb) != 0) {
        return -1;
    }

    cp->display = ds;
    cp->flags.is_display_valid = true;
    return 0;
}

static void con_draw_glyph(struct con* _Nonnull cp, const char* _Nonnull gp, int xc, int yc, const color_t* _Nonnull fg_color, const color_t* _Nonnull bg_color)
{
    cp->line_planes[yc] |= (uint8_t)(fg_color->u.index | bg_color->u.index);

    for (size_t p = 0; p < cp->pixels.planeCount; p++) {
        const int_fast8_t fg_one = fg_color->u.index & (1 << p);
        const int_fast8_t bg_one = bg_color->u.index & (1 << p);
        register const size_t bytesPerRow = cp->pixels.bytesPerRow;
        register const char* sp = gp;
        register uint8_t* dp = (uint8_t*)cp->pixels.plane[p] + (yc << 3) * bytesPerRow + xc;

        if (fg_one && !bg_one) {
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
        }
        else if (!fg_one && bg_one) {
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
        }
        else if(fg_one && bg_one) {
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
        }
        else {
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
        }
    }
}

// Makes the vertical strokes of a glyph one pixel wider and/or draws a line in the
// bottom row. The bold style keeps gaps that are a single pixel wide open. Characters
// like 'M' and '#' would be hard to read otherwise. Processes 4 rows at once.
static void con_style_glyph(const char* _Nonnull gp, bool is_bold, bool is_underlined, uint32_t dst[2])
{
    uint32_t r0 = ((const uint32_t*)gp)[0];
    uint32_t r1 = ((const uint32_t*)gp)[1];

    if (is_bold) {
        // The masks keep the pixels of a row from moving to the next row
        r0 |= ((r0 >> 1) & 0x7f7f7f7ful) & ~((r0 << 1) & 0xfefefefeul);
        r1 |= ((r1 >> 1) & 0x7f7f7f7ful) & ~((r1 << 1) & 0xfefefefeul);
    }
    if (is_underlined) {
        r1 |= 0xfful;
    }

    dst[0] = r0;
    dst[1] = r1;
}

void con_draw_char(struct con* _Nonnull cp, uint32_t ch, int xc, int yc)
{
    const int max_x = cp->pixels_width >> 3;
    const int max_y = cp->pixels_height >> 3;
    
    if (xc >= 0 && yc >= 0 && xc < max_x && yc < max_y) {
        if (cp->rendition.is_hidden) {
            ch = ' ';
        }

        const color_t* fg_color = (cp->rendition.is_reverse) ? &cp->bg_color : &cp->fg_color;
        const color_t* bg_color = (cp->rendition.is_reverse) ? &cp->fg_color : &cp->bg_color;
        const char* gp = font_glyph(cp->font, ch);
        uint32_t styled_glyph[2];

        if (cp->rendition.is_bold || cp->rendition.is_underlined) {
            con_style_glyph(gp, cp->rendition.is_bold, cp->rendition.is_underlined, styled_glyph);
            gp = (const char*)styled_glyph;
        }

        con_draw_glyph(cp, gp, xc, yc, fg_color, bg_color);
    }
}

// Sets all pixels of 'nchars' character cells in a single plane to 0 or 1.
static void con_fill_cells(uint8_t* _Nonnull dp, size_t bytesPerRow, int val, size_t nchars)
{
    if (nchars == bytesPerRow) {
        // The rows are contiguous in memory
        memset(dp, val, nchars << 3);
        return;
    }

    for (int i = 0; i < 8; i++) {
        if (nchars >= 16) {
            memset(dp, val, nchars);
        }
        else {
            // Not worth a function call
            register uint8_t* p = dp;

            for (register size_t n = nchars; n > 0; n--) {
                *p++ = val;
            }
        }
        dp += bytesPerRow;
    }
}

// Draws 'nglyphs' glyphs next to each other in a single plane. This is the innermost loop
// of all text output. It is a separate function so that everything fits in registers.
static void con_draw_glyphs(register uint8_t* _Nonnull dst, register size_t bytesPerRow, register const char* const* _Nonnull glyphs, register size_t nglyphs)
{
    while (nglyphs-- > 0) {
        register const char* sp = *glyphs++;
        register uint8_t* dp = dst++;

        *dp = *sp++;    dp += bytesPerRow;
        *dp = *sp++;    dp += bytesPerRow;
        *dp = *sp++;    dp += bytesPerRow;
        *dp = *sp++;    dp += bytesPerRow;
        *dp = *sp++;    dp += bytesPerRow;
        *dp = *sp++;    dp += bytesPerRow;
        *dp = *sp++;    dp += bytesPerRow;
        *dp = *sp++;
    }
}

// Same as con_draw_glyphs() but draws the glyphs inverted
static void con_draw_inverse_glyphs(register uint8_t* _Nonnull dst, register size_t bytesPerRow, register const char* const* _Nonnull glyphs, register size_t nglyphs)
{
    while (nglyphs-- > 0) {
        register const char* sp = *glyphs++;
        register uint8_t* dp = dst++;

        *dp = ~(*sp++); dp += bytesPerRow;
        *dp = ~(*sp++); dp += bytesPerRow;
        *dp = ~(*sp++); dp += bytesPerRow;
        *dp = ~(*sp++); dp += bytesPerRow;
        *dp = ~(*sp++); dp += bytesPerRow;
        *dp = ~(*sp++); dp += bytesPerRow;
        *dp = ~(*sp++); dp += bytesPerRow;
        *dp = ~(*sp++);
    }
}

// Looks up the glyphs of 'nchars' ASCII characters.
static void con_get_glyphs(const struct font* _Nonnull fp, register const unsigned char* _Nonnull chars, register size_t nchars, register const char** _Nonnull glyphs)
{
    register const char* const base = fp->glyphs;
    register const uint16_t* const encoding = fp->encoding;

    while (nchars-- > 0) {
        *glyphs++ = base + encoding[*chars++];
    }
}

// Draws at most MAX_RUN_LENGTH characters
static void con_draw_run(struct con* _Nonnull cp, const unsigned char* _Nonnull chars, size_t nchars, int xc, int yc)
{
    const rendition_t* rp = &cp->rendition;
    const size_t bytesPerRow = cp->pixels.bytesPerRow;
    const size_t offset = (yc << 3) * bytesPerRow + xc;
    const int fg_idx = (rp->is_reverse) ? cp->bg_color.u.index : cp->fg_color.u.index;
    const int bg_idx = (rp->is_reverse) ? cp->fg_color.u.index : cp->bg_color.u.index;
    const char* glyphs[MAX_RUN_LENGTH];
    uint32_t styled_glyphs[MAX_RUN_LENGTH][2];

    if (rp->is_hidden) {
        const char* gp = font_glyph(cp->font, ' ');

        for (size_t i = 0; i < nchars; i++) {
            glyphs[i] = gp;
        }
    }
    else {
        con_get_glyphs(cp->font, chars, nchars, glyphs);
    }

    if (rp->is_bold || rp->is_underlined) {
        for (size_t i = 0; i < nchars; i++) {
            con_style_glyph(glyphs[i], rp->is_bold, rp->is_underlined, styled_glyphs[i]);
            glyphs[i] = (const char*)styled_glyphs[i];
        }
    }

    for (size_t p = 0; p < cp->pixels.planeCount; p++) {
        const int fg_one = fg_idx & (1 << p);
        const int bg_one = bg_idx & (1 << p);
        uint8_t* dp = (uint8_t*)cp->pixels.plane[p] + offset;

        if (fg_one && !bg_one) {
            con_draw_glyphs(dp, bytesPerRow, glyphs, nchars);
        }
        else if (!fg_one && bg_one) {
            con_draw_inverse_glyphs(dp, bytesPerRow, glyphs, nchars);
        }
        else {
            // The glyphs are invisible in this plane
            if (fg_one || (cp->line_planes[yc] & (1 << p))) {
                con_fill_cells(dp, bytesPerRow, (fg_one) ? 0xff : 0x00, nchars);
            }
        }
    }

    cp->line_planes[yc] |= (uint8_t)(fg_idx | bg_idx);
}

// Does the same as con_draw_char() for every character, but does the work that doesn't
// depend on the character only once per run.
void con_draw_text(struct con* _Nonnull cp, const unsigned char* _Nonnull chars, size_t nchars, int xc, int yc)
{
    while (nchars > 0) {
        const size_t n = __min(nchars, MAX_RUN_LENGTH);

        con_draw_run(cp, chars, n, xc, yc);
        chars += n;
        nchars -= n;
        xc += n;
    }
}

// Copies 'nchars' character cells of a line in a single plane.
static void con_copy_cells(uint8_t* _Nonnull dp, const uint8_t* _Nonnull sp, size_t bytesPerRow, size_t nchars)
{
    if (nchars == bytesPerRow) {
        // The rows are contiguous in memory
        memmove(dp, sp, nchars << 3);
        return;
    }

    for (int i = 0; i < 8; i++) {
        memmove(dp, sp, nchars);
        dp += bytesPerRow;
        sp += bytesPerRow;
    }
}

// Copies the content of 'src' to 'dst'. Does not change the cursor
// position. Skips bitplanes that are blank in the source and destination line.
void con_copy_rect(struct con* _Nonnull cp, rect_t src, point_t dst)
{
    const rect_t src_r = rect_intersection(src, cp->bounds);
    const rect_t dst_r = rect_intersection(rect_make(dst.x, dst.y, dst.x + rect_width(src), dst.y + rect_height(src)), cp->bounds);
    const int x_offset = dst_r.left - src_r.left;
    const int y_offset = dst_r.top - src_r.top;
    const size_t bytesPerRow = cp->pixels.bytesPerRow;

    // Note that a clipped rectangle may end up with a negative width or height
    if (rect_is_empty(src_r) || rect_is_empty(dst_r) || (x_offset == 0 && y_offset == 0)) {
        return;
    }

    const int w = __min(rect_width(src_r), rect_width(dst_r));
    const int h = __min(rect_height(src_r), rect_height(dst_r));
    const bool is_full_line = (w == rect_width(cp->bounds)) ? true : false;

    for (int i = 0; i < h; i++) {
        // Copy the lines bottom up if they move down. Otherwise a line would be
        // overwritten before it is copied if source and destination overlap
        const int src_y = src_r.top + ((y_offset > 0) ? h - 1 - i : i);
        const int dst_y = src_y + y_offset;
        const uint8_t src_planes = cp->line_planes[src_y];
        const uint8_t used_planes = src_planes | cp->line_planes[dst_y];

        for (size_t p = 0; p < cp->pixels.planeCount; p++) {
            uint8_t* plane = cp->pixels.plane[p];
            uint8_t* dp = plane + (dst_y << 3) * bytesPerRow + dst_r.left;

            if (src_planes & (1 << p)) {
                con_copy_cells(dp, plane + (src_y << 3) * bytesPerRow + src_r.left, bytesPerRow, w);
            }
            else if (used_planes & (1 << p)) {
                con_fill_cells(dp, bytesPerRow, 0x00, w);
            }
        }

        cp->line_planes[dst_y] = (is_full_line) ? src_planes : used_planes;
    }
}

// Fills the content of 'rect' with the character 'ch'. Does not change the
// cursor position.
void con_fill_rect(struct con* _Nonnull cp, rect_t rect, char ch)
{
    if (ch < 32 || ch == 127) {
        return;
    }


    // Erased cells use the current background color, but never the reverse
    // video attribute (VT100/xterm behavior). Scrolling, ED, EL, DCH, etc. all
    // erase with this function
    const color_t* bg_color = &cp->bg_color;
    const rect_t r = rect_intersection(rect, cp->bounds);

    // Note that a clipped rectangle may end up with a negative width or height
    if (rect_is_empty(r)) {
        return;
    }

    if (ch == ' ') {
        const uint8_t bg_planes = (uint8_t)bg_color->u.index;
        const size_t bytesPerRow = cp->pixels.bytesPerRow;
        const int w = rect_width(r);
        const bool is_full_line = (w == rect_width(cp->bounds)) ? true : false;

        for (int y = r.top; y < r.bottom; y++) {
            const uint8_t used_planes = cp->line_planes[y] | bg_planes;

            for (size_t p = 0; p < cp->pixels.planeCount; p++) {
                // Nothing to do if the plane is already blank
                if (used_planes & (1 << p)) {
                    uint8_t* dp = (uint8_t*)cp->pixels.plane[p] + (y << 3) * bytesPerRow + r.left;

                    con_fill_cells(dp, bytesPerRow, (bg_planes & (1 << p)) ? 0xff : 0x00, w);
                }
            }

            cp->line_planes[y] = (is_full_line) ? bg_planes : used_planes;
        }

        return;
    }

    const color_t* fg_color = &cp->fg_color;
    const char* gp = font_glyph(cp->font, (unsigned char)ch);

    for (int y = r.top; y < r.bottom; y++) {
        for (int x = r.left; x < r.right; x++) {
            con_draw_glyph(cp, gp, x, y, fg_color, bg_color);
        }
    }
}
