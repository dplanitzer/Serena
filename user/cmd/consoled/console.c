// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "console_priv.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>
#include <serena/fd.h>


struct con* _Nullable con_create(int term_fd)
{
    struct con* cp = calloc(1, sizeof(struct con));

    if (cp == NULL) {
        return NULL;
    }

    cp->term_fd = term_fd;
    cp->compat_mode = COMPAT_ANSI;
    __utf8_state_init(&cp->utf8);


    // Initialize the ANSI escape sequence parser
    vtparser_init(&cp->vtparser, (vt52parse_callback_t)vt52_parse_byte, (vt500parse_callback_t)vt100_parse_byte, cp);


    // Initialize the video subsystem and reset the console to the default
    // configuration
    if (con_init_video(cp) != 0 || con_reset(cp) != 0) {
        con_destroy(cp);
        return NULL;
    }

    con_clear_screen(cp, CLEAR_SCREEN_ALL_AND_SCROLLBACK);
    con_update_cursor(cp);

    return cp;
}

// Note that this may be called on a partially initialized console if
// con_create() fails.
void con_destroy(struct con* _Nullable cp)
{
    if (cp) {
        con_deinit_video(cp);
        tabs_deinit(&cp->tabs);
        free(cp);
    }
}

// Returns 0 on success and -1 with errno set on failure. Everything but the tab
// stops is reset if this fails.
int con_reset(struct con* _Nonnull cp)
{
    cp->gl = CHARSET_G0;
    cp->gl_ss23 = -1;
    cp->g[CHARSET_G0] = &font_vt100_us;
    cp->g[CHARSET_G1] = &font_vt100_uk;
    cp->g[CHARSET_G2] = &font_vt100_uk;
    cp->g[CHARSET_G3] = &font_vt100_ldcs;

    cp->line_height = font_height(cp->g[CHARSET_G0]);
    cp->char_width = font_width(cp->g[CHARSET_G0]);

    cp->bounds = rect_make(0, 0, cp->pixels_width / cp->char_width, cp->pixels_height / cp->line_height);

    con_reset_rendition(cp);
    con_move_to(cp, 0, 0);

    // The saved cursor state must always be valid, since a restore (DECRC)
    // may come before any save (DECSC)
    con_save_cursor(cp);

    cp->flags.is_cursor_blinker_on = true;
    cp->flags.is_cursor_visible = true;
    cp->flags.is_auto_wrap = true;
    cp->flags.is_insert_mode = false;

    // Keep the old tab stops if we can't allocate the new ones
    struct tabs new_tabs;
    if (tabs_init(&new_tabs, __max(rect_width(cp->bounds) / 8, 0), 8) != 0) {
        return -1;
    }
    tabs_deinit(&cp->tabs);
    cp->tabs = new_tabs;
    
    return 0;
}

void con_reset_rendition(struct con* _Nonnull cp)
{
    con_set_default_fg_color(cp);
    con_set_default_bg_color(cp);
    cp->rendition.is_bold = 0;
    cp->rendition.is_dimmed = 0;
    cp->rendition.is_italic = 0;
    cp->rendition.is_underlined = 0;
    cp->rendition.is_blink = 0;
    cp->rendition.is_reverse = 0;
    cp->rendition.is_hidden = 0;
    cp->rendition.is_strikethrough = 0;
}

// Switches the console to the given compatibility mode
void con_set_compat_mode(struct con* _Nonnull cp, compat_mode_t mode)
{
    vtparser_mode_t vtmode;

    switch (mode) {
        case COMPAT_VT52:
            vtmode = VTPARSER_MODE_VT52;
            cp->flags.is_insert_mode = false;
            cp->flags.is_auto_wrap = false;
            break;

        case COMPAT_VT52_ATARI:
            vtmode = VTPARSER_MODE_VT52_ATARI;
            cp->flags.is_insert_mode = false;
            cp->flags.is_auto_wrap = false;
            break;

        case COMPAT_VT100:
            vtmode = VTPARSER_MODE_VT100;
            break;

        default:
            abort();
            break;
    }

    vtparser_set_mode(&cp->vtparser, vtmode);
    cp->compat_mode = mode;

    cp->gl = CHARSET_G0;
    cp->gl_ss23 = -1;
}

// Scrolls the content of the console screen. 'clip' defines a viewport
// through which a virtual document is visible. This viewport is scrolled by
// 'dx' / 'dy' character cells. Positive values move the viewport down/right
// (and scroll the virtual document up/left) and negative values move the
// viewport up/left (and scroll the virtual document down/right).
static void con_scroll_by(struct con* _Nonnull cp, int dx, int dy)
{
    const rect_t clip = cp->bounds;
    const int abs_dx = __abs(dx), abs_dy = __abs(dy);

    if (abs_dx < rect_width(clip) && abs_dy < rect_height(clip)) {
        if (abs_dx > 0 || abs_dy > 0) {
            rect_t copy_r;
            point_t dst;

            copy_r.left = (dx < 0) ? clip.left : clip.left + abs_dx;
            copy_r.top = (dy < 0) ? clip.top : clip.top + abs_dy;
            copy_r.right = (dx < 0) ? clip.right - abs_dx : clip.right;
            copy_r.bottom = (dy < 0) ? clip.bottom - abs_dy : clip.bottom;

            dst.x = (dx < 0) ? clip.left + abs_dx : clip.left;
            dst.y = (dy < 0) ? clip.top + abs_dy : clip.top;

            con_copy_rect(cp, copy_r, dst);
        }


        if (abs_dy > 0) {
            rect_t v_clear;

            v_clear.left = clip.left;
            v_clear.top = (dy < 0) ? clip.top : clip.bottom - abs_dy;
            v_clear.right = clip.right;
            v_clear.bottom = (dy < 0) ? clip.top + abs_dy : clip.bottom;
            con_fill_rect(cp, v_clear, ' ');
        }


        if (abs_dx > 0) {
            rect_t h_clear;

            h_clear.left = (dx < 0) ? clip.left : clip.right - abs_dx;
            h_clear.top = (dy < 0) ? clip.top + abs_dy : clip.top;
            h_clear.right = (dx < 0) ? clip.left + abs_dx : clip.right;
            h_clear.bottom = (dy < 0) ? clip.bottom : clip.bottom - abs_dy;

            con_fill_rect(cp, h_clear, ' ');
        }
    }
    else {
        con_clear_screen(cp, CLEAR_SCREEN_ALL);
    }
}

// Clears the console screen.
// \param cp the console
// \param mode the clear screen mode
void con_clear_screen(struct con* _Nonnull cp, clear_screen_t mode)
{
    switch (mode) {
        case CLEAR_SCREEN_TO_END:
            con_fill_rect(cp, rect_make(cp->x, cp->y, cp->bounds.right, cp->y + 1), ' ');
            con_fill_rect(cp, rect_make(0, cp->y + 1, cp->bounds.right, cp->bounds.bottom), ' ');
            break;

        case CLEAR_SCREEN_TO_BEGINNING:
            // Includes the character at the cursor position
            con_fill_rect(cp, rect_make(0, cp->y, cp->x + 1, cp->y + 1), ' ');
            con_fill_rect(cp, rect_make(0, 0, cp->bounds.right, cp->y), ' ');
            break;

        case CLEAR_SCREEN_ALL:
        case CLEAR_SCREEN_ALL_AND_SCROLLBACK:
            con_fill_rect(cp, cp->bounds, ' ');
            break;

        default:
            // Ignore
            break;
    }
}

// Clears the specified line. Does not change the cursor position.
void con_clear_line(struct con* _Nonnull cp, int y, clear_line_t mode)
{
    if (rect_contains(cp->bounds, 0, y)) {
        int left, right;

        switch (mode) {
            case CLEAR_LINE_TO_END:
                left = cp->x;
                right = cp->bounds.right;
                break;

            case CLEAR_LINE_TO_BEGINNING:
                // Includes the character at the cursor position
                left = 0;
                right = cp->x + 1;
                break;

            case CLEAR_LINE_ALL:
                left = 0;
                right = cp->bounds.right;
                break;

            default:
                // Ignore
                return;
        }

        con_fill_rect(cp, rect_make(left, y, right, y + 1), ' ');
    }
}

void con_save_cursor(struct con* _Nonnull cp)
{
    cp->saved_cursor.gl = cp->gl;
    cp->saved_cursor.x = cp->x;
    cp->saved_cursor.y = cp->y;
    cp->saved_cursor.fg_color = cp->fg_color;
    cp->saved_cursor.bg_color = cp->bg_color;
    cp->saved_cursor.rendition = cp->rendition;
}

void con_restore_cursor(struct con* _Nonnull cp)
{
    cp->gl = cp->saved_cursor.gl;
    cp->gl_ss23 = -1;
    cp->rendition = cp->saved_cursor.rendition;
    con_set_fg_color(cp, cp->saved_cursor.fg_color);
    con_set_bg_color(cp, cp->saved_cursor.bg_color);
    con_move_to(cp, cp->saved_cursor.x, cp->saved_cursor.y);
}

// Scrolling is expensive because the CPU has to copy the whole screen. So if we
// have to scroll up by a line, then we look ahead in the output that we haven't
// processed yet and we scroll by all the lines that it is going to need in one go.
//
// This function returns how many more times the output is going to scroll the
// screen up by a line, assuming that the cursor is in column 'x' of the bottom
// line. The caller scrolls by this many additional lines and places the cursor the
// same number of lines above the bottom line. The output then fills in the lines
// and the end result is the same as if we would have scrolled line by line.
//
// This only works if the output does nothing but print characters and advance to
// the next line. So we stop at the first byte that may do something else, like
// an escape sequence. We also stop at a non-ASCII character to keep this simple.
// At most 'max_count' is returned.
static int con_count_upcoming_scrolls(struct con* _Nonnull cp, int x, int max_count)
{
    const int max_x = cp->bounds.right - 1;
    const unsigned char* p = cp->ahead;
    int count = 0;

    // The upcoming bytes belong to an escape sequence if we're in the middle of one
    if (!vtparser_isground(&cp->vtparser)) {
        return 0;
    }

    while (p < cp->ahead_end && count < max_count) {
        const unsigned char ch = *p++;

        if (ch >= 0x20 && ch < 0x7f) {
            if (x < max_x) {
                x++;
            }
            else if (cp->flags.is_auto_wrap) {
                x = 0;
                count++;
            }
        }
        else if (ch == '\n') {
            x = 0;
            count++;
        }
        else if (ch == '\r') {
            x = 0;
        }
        else if (ch == '\t') {
            x = __min(tabs_next(&cp->tabs, x, rect_width(cp->bounds)), max_x);
        }
        else {
            break;
        }
    }

    return count;
}

// Scrolls the screen up because the cursor has moved to line 'y', which is below
// the bottom line. 'x' is the new column of the cursor. Returns the new line of the
// cursor.
static int con_scroll_up_to_line(struct con* _Nonnull cp, int x, int y)
{
    const int max_y = cp->bounds.bottom - 1;
    const int extra_lines = con_count_upcoming_scrolls(cp, x, max_y);

    con_scroll_by(cp, 0, y - max_y + extra_lines);
    return max_y - extra_lines;
}

// Moves the console position by the given delta values.
// \param cp the console
// \param mode how the cursor movement should be handled if it tries to go past the margins
// \param dx the X delta
// \param dy the Y delta
void con_move_by(struct con* _Nonnull cp, move_mode_t mode, int dx, int dy)
{
    if (dx == 0 && dy == 0) {
        return;
    }
    
    const int min_x = 0;
    const int min_y = 0;
    const int max_x = cp->bounds.right - 1;
    const int max_y = cp->bounds.bottom - 1;
    int x = cp->x + dx;
    int y = cp->y + dy;

    switch (mode) {
        case MOVE_CLAMP:
            x = __max(__min(x, max_x), min_x);
            y = __max(__min(y, max_y), min_y);
            break;

        case MOVE_AUTO_WRAP:
            if (x < min_x) {
                x = min_x;
            }
            else if (x > max_x) {
                x = min_x;
                y++;
            }

            if (y < min_y) {
                con_scroll_by(cp, 0, y);
                y = min_y;
            }
            else if (y > max_y) {
                y = con_scroll_up_to_line(cp, x, y);
            }
            break;

        case MOVE_AUTO_SCROLL:
            x = __max(__min(x, max_x), min_x);

            if (y < min_y) {
                con_scroll_by(cp, 0, y);
                y = min_y;
            }
            else if (y > max_y) {
                y = con_scroll_up_to_line(cp, x, y);
            }

            break;

        default:
            abort();
            break;
    }

    cp->x = x;
    cp->y = y;
}

// Sets the console position. The next print() will start printing at this
// location.
// \param cp the console
// \param x the X position
// \param y the Y position
void con_move_to(struct con* _Nonnull cp, int x, int y)
{
    con_move_by(cp, MOVE_CLAMP, x - cp->x, y - cp->y);
}


// Sends a terminal report to the application. This never blocks. The terminal
// drops the report if the application doesn't read its input.
void con_post_report(struct con* _Nonnull cp, const char* _Nonnull msg)
{
    const size_t len = strlen(msg);

    if (len > 0) {
        (void)fd_write(cp->term_fd, msg, len);
    }
}


////////////////////////////////////////////////////////////////////////////////
// Processing input bytes
////////////////////////////////////////////////////////////////////////////////

// Maps the given Unicode code point to a glyph and prints it. Code points
// U+0000 - U+007F go through the active character set (GL).
// \param cp the console
// \param ch the code point
void con_print_char(struct con* _Nonnull cp, uint32_t ch)
{
    // The cursor position is always valid and inside the framebuffer
    if (cp->flags.is_insert_mode) {
        con_copy_rect(cp, rect_make(cp->x, cp->y, cp->bounds.right - 1, cp->y + 1), point_make(cp->x + 1, cp->y));
    }

    con_draw_char(cp, ch, cp->x, cp->y);
    con_move_by(cp, (cp->flags.is_auto_wrap) ? MOVE_AUTO_WRAP : MOVE_CLAMP, 1, 0);

    // A single shift (SS2, SS3) applies to the next printed character only
    if (cp->gl_ss23 >= 0) {
        cp->gl = cp->gl_ss23;
        cp->gl_ss23 = -1;
    }
}

void con_bell(struct con* _Nonnull cp)
{
    // XXX implement me
    // XXX flash screen?
}

void con_tab(struct con* _Nonnull cp)
{
    con_move_to(cp, tabs_next(&cp->tabs, cp->x, rect_width(cp->bounds)), cp->y);
}

// Line feed may be IND or NEL depending on a setting (that doesn't exist yet)
void con_linefeed(struct con* _Nonnull cp)
{
    con_move_by(cp, MOVE_AUTO_SCROLL, -cp->x, 1);
}

void con_backspace(struct con* _Nonnull cp)
{
    if (cp->x > 0) {
        // BS moves 1 cell to the left. It moves all characters in the line and
        // to the right of the cursor one column to the left if insertion mode
        // is enabled.
        if (cp->flags.is_insert_mode) {
            con_copy_rect(cp, rect_make(cp->x, cp->y, cp->bounds.right, cp->y + 1), point_make(cp->x - 1, cp->y));
            con_fill_rect(cp, rect_make(cp->bounds.right - 1, cp->y, cp->bounds.right, cp->y + 1), ' ');
        }
        con_move_by(cp, MOVE_CLAMP, -1, 0);
    }
}

void con_delete_char(struct con* _Nonnull cp)
{
    // Destructive DEL (appropriate for replace mode)
#if 0
    if (cp->x > 0) {
        con_move_by(cp, MOVE_CLAMP, -1, 0);
        con_draw_char(cp, ' ', cp->x, cp->y);
    }
#endif
    if (cp->x < cp->bounds.right - 1) {
        // DEL does not change the position.
        con_copy_rect(cp, rect_make(cp->x + 1, cp->y, cp->bounds.right, cp->y + 1), point_make(cp->x, cp->y));
        con_fill_rect(cp, rect_make(cp->bounds.right - 1, cp->y, cp->bounds.right, cp->y + 1), ' ');
    }
}

// Deletes 'nchars' characters at the cursor position. The characters to the
// right of the deleted characters move left and blanks fill the end of the line.
void con_delete_chars(struct con* _Nonnull cp, int nchars)
{
    nchars = __max(__min(nchars, cp->bounds.right - cp->x), 0);
    if (nchars == 0) {
        return;
    }

    con_copy_rect(cp, rect_make(cp->x + nchars, cp->y, cp->bounds.right, cp->y + 1), point_make(cp->x, cp->y));
    con_fill_rect(cp, rect_make(cp->bounds.right - nchars, cp->y, cp->bounds.right, cp->y + 1), ' ');
}

// Inserts 'nlines' blank lines at the cursor line. The cursor line and the
// lines below it move down and lines that move past the bottom margin are
// lost. Moves the cursor to the first column.
void con_insert_lines(struct con* _Nonnull cp, int nlines)
{
    nlines = __max(__min(nlines, cp->bounds.bottom - cp->y), 0);

    if (nlines > 0) {
        con_copy_rect(cp, rect_make(0, cp->y, cp->bounds.right, cp->bounds.bottom - nlines), point_make(0, cp->y + nlines));
        con_fill_rect(cp, rect_make(0, cp->y, cp->bounds.right, cp->y + nlines), ' ');
    }
    con_move_to(cp, 0, cp->y);
}

// Deletes 'nlines' lines starting at the cursor line. The lines below them move
// up and blank lines are added at the bottom margin. Moves the cursor to the
// first column.
void con_delete_lines(struct con* _Nonnull cp, int nlines)
{
    nlines = __max(__min(nlines, cp->bounds.bottom - cp->y), 0);

    if (nlines > 0) {
        con_copy_rect(cp, rect_make(0, cp->y + nlines, cp->bounds.right, cp->bounds.bottom), point_make(0, cp->y));
        con_fill_rect(cp, rect_make(0, cp->bounds.bottom - nlines, cp->bounds.right, cp->bounds.bottom), ' ');
    }
    con_move_to(cp, 0, cp->y);
}

// Processes a decoded code point of the output stream. C0 controls and ASCII
// characters go through the escape sequence parser. All other code points are
// printed if the parser is in its ground state and are ignored inside of an
// escape sequence. The C1 controls U+0080 - U+009F are not supported and
// ignored.
static void con_process_char(struct con* _Nonnull cp, uint32_t ch)
{
    if (ch < 0x80) {
        vtparser_byte(&cp->vtparser, (unsigned char)ch);
    }
    else if (ch >= 0xa0 && vtparser_isground(&cp->vtparser)) {
        con_print_char(cp, ch);
    }
}

// Decodes the given UTF-8 byte sequence and processes the resulting code points.
// A character may span multiple writes. Invalid byte sequences are printed as
// the replacement character.
static void con_write_bytes(struct con* _Nonnull cp, const unsigned char* _Nonnull chars, ssize_t nbytes)
{
    // Index based so that a buffer at the end of the address space can't make
    // an end pointer wrap around
    for (ssize_t i = 0; i < nbytes; i++) {
        const unsigned char by = chars[i];

        // Fast path for ASCII
        if (by < 0x80 && __utf8_state_isinitial(&cp->utf8)) {
            cp->ahead = &chars[i + 1];
            cp->ahead_end = &chars[nbytes];
            vtparser_byte(&cp->vtparser, by);
            continue;
        }

        // No look ahead because we may process 'by' twice
        cp->ahead = cp->ahead_end;

        for (;;) {
            const bool was_pending = !__utf8_state_isinitial(&cp->utf8);
            uint32_t ch;
            const int r = __utf8_decode(&cp->utf8, (const char*)&by, 1, &ch);

            if (r > 0) {
                con_process_char(cp, ch);
            }
            else if (r == __UTF8_INVALID) {
                con_process_char(cp, UNICODE_REPLACEMENT_CHAR);

                // 'by' broke off an incomplete character. It may start a new
                // character (e.g. ESC), so decode it again from the initial
                // state
                if (was_pending) {
                    continue;
                }
            }
            break;
        }
    }

    // The buffer belongs to the caller
    cp->ahead = NULL;
    cp->ahead_end = NULL;
}

void con_write(struct con* _Nonnull cp, const void* _Nonnull buf, size_t nbytes)
{
    con_write_bytes(cp, buf, (ssize_t)nbytes);
    con_update_cursor(cp);
}

void con_get_bounds(struct con* _Nonnull cp, tty_bounds_t* _Nonnull scr)
{
    scr->columns = cp->bounds.right;
    scr->rows = cp->bounds.bottom;
}
