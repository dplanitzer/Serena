// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "console_priv.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>
#include <serena/fd.h>


struct con* _Nullable con_create(int term_fd, const char* _Nonnull emu_name)
{
    struct con* cp = calloc(1, sizeof(struct con));

    if (cp == NULL) {
        return NULL;
    }

    cp->term_fd = term_fd;
    __utf8_state_init(&cp->utf8);


    // Initialize the video subsystem and reset the console to the default
    // configuration
    if (con_init_video(cp) != 0 || con_reset(cp) != 0 || con_set_emu(cp, emu_name) != 0) {
        con_destroy(cp);
        return NULL;
    }

    con_clear_screen(cp, CLEAR_SCREEN_ALL_AND_SCROLLBACK);
    cp->flags.is_cursor_on = cp->flags.is_cursor_visible;
    if (con_update_display(cp) != 0) {
        con_destroy(cp);
        return NULL;
    }

    return cp;
}

// Note that this may be called on a partially initialized console if
// con_create() fails.
void con_destroy(struct con* _Nullable cp)
{
    if (cp) {
        while (cp->emus) {
            struct emu* ep = cp->emus;

            cp->emus = ep->next;
            ep->ops->destroy(ep);
        }

        con_deinit_video(cp);
        tabs_deinit(&cp->tabs);
        free(cp);
    }
}

// Returns 0 on success and -1 with errno set on failure. Everything but the tab
// stops is reset if this fails.
int con_reset(struct con* _Nonnull cp)
{
    cp->font = &font_vt100_us;
    cp->line_height = font_height(cp->font);
    cp->char_width = font_width(cp->font);

    cp->bounds = rect_make(0, 0, cp->pixels_width / cp->char_width, cp->pixels_height / cp->line_height);
    cp->margin_top = cp->bounds.top;
    cp->margin_bottom = cp->bounds.bottom;
    cp->flags.is_origin_mode = false;
    cp->flags.is_newline_mode = true;

    con_reset_rendition(cp);
    con_set_reverse_screen(cp, false);
    con_move_to(cp, 0, 0);

    // The saved cursor state must always be valid, since a restore (DECRC)
    // may come before any save (DECSC)
    con_save_cursor(cp);

    cp->flags.is_cursor_blinker_on = true;
    cp->flags.is_cursor_visible = true;
    con_set_auto_wrap(cp, true);
    cp->flags.is_insert_mode = false;
    cp->flags.is_auto_repeat = true;
    cp->flags.is_app_keypad = false;
    cp->flags.is_app_cursor_keys = false;

    // Keep the old tab stops if we can't allocate the new ones
    struct tabs new_tabs;
    if (tabs_init(&new_tabs, __max(rect_width(cp->bounds) / 8, 0), 8) != 0) {
        return -1;
    }
    tabs_deinit(&cp->tabs);
    cp->tabs = new_tabs;
    
    return 0;
}

void con_set_display_mode(struct con* _Nonnull cp, int width, int height, int format, bool is_double_buffered)
{
    struct tabs new_tabs;
    tty_bounds_t scr;

    if (con_switch_video(cp, width, height, format, is_double_buffered) != 0) {
        return;
    }

    cp->bounds = rect_make(0, 0, cp->pixels_width / cp->char_width, cp->pixels_height / cp->line_height);
    cp->margin_top = cp->bounds.top;
    cp->margin_bottom = cp->bounds.bottom;
    cp->flags.is_origin_mode = false;
    con_move_to(cp, 0, 0);
    con_save_cursor(cp);
    con_clear_screen(cp, CLEAR_SCREEN_ALL_AND_SCROLLBACK);

    // Keep the old tab stops if we can't allocate the new ones
    if (tabs_init(&new_tabs, __max(rect_width(cp->bounds) / 8, 0), 8) == 0) {
        tabs_deinit(&cp->tabs);
        cp->tabs = new_tabs;
    }

    con_get_bounds(cp, &scr);
    (void)tty_setbounds(cp->term_fd, &scr);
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

// Switches the console to the terminal emulator with the given name. Creates the
// emulator if this is the first time that it is used.
int con_set_emu(struct con* _Nonnull cp, const char* _Nonnull name)
{
    const struct emu_ops* ops = emu_lookup(name);
    struct emu* ep = cp->emus;

    if (ops == NULL) {
        errno = EINVAL;
        return -1;
    }

    while (ep && ep->ops != ops) {
        ep = ep->next;
    }

    if (ep == NULL) {
        ep = ops->create(cp);
        if (ep == NULL) {
            return -1;
        }
        ep->next = cp->emus;
        cp->emus = ep;
    }

    // Don't free the old emulator. It may be the one that is calling us and we
    // may come back to it.
    cp->emu = ep;
    ops->activate(ep);

    return 0;
}

bool con_is_auto_repeat(struct con* _Nonnull cp)
{
    return cp->flags.is_auto_repeat;
}

size_t con_map_key(struct con* _Nonnull cp, char32_t ch, uint32_t flags, char* _Nonnull buf)
{
    // The main vcpu may switch to another emulator at any time. Old emulators stay
    // around until the console is destroyed.
    const struct emu* ep = cp->emu;

    return ep->ops->map_key(ep, ch, flags, buf);
}

// Scrolls the content of the scroll region. 'clip' defines a viewport
// through which a virtual document is visible. This viewport is scrolled by
// 'dx' / 'dy' character cells. Positive values move the viewport down/right
// (and scroll the virtual document up/left) and negative values move the
// viewport up/left (and scroll the virtual document down/right).
static void con_scroll_by(struct con* _Nonnull cp, int dx, int dy)
{
    const rect_t clip = rect_make(cp->bounds.left, cp->margin_top, cp->bounds.right, cp->margin_bottom);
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
        con_fill_rect(cp, clip, ' ');
    }
}

// Clears the console screen.
// \param cp the console
// \param mode the clear screen mode
void con_clear_screen(struct con* _Nonnull cp, clear_screen_t mode)
{
    cp->flags.is_wrap_pending = false;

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
    cp->flags.is_wrap_pending = false;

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

void con_set_auto_wrap(struct con* _Nonnull cp, bool on)
{
    cp->flags.is_auto_wrap = on;
    if (!on) {
        cp->flags.is_wrap_pending = false;
    }
}

void con_save_cursor(struct con* _Nonnull cp)
{
    cp->saved_cursor.x = cp->x;
    cp->saved_cursor.y = cp->y;
    cp->saved_cursor.is_wrap_pending = cp->flags.is_wrap_pending;
    cp->saved_cursor.is_origin_mode = cp->flags.is_origin_mode;
    cp->saved_cursor.fg_color = cp->fg_color;
    cp->saved_cursor.bg_color = cp->bg_color;
    cp->saved_cursor.rendition = cp->rendition;
}

void con_restore_cursor(struct con* _Nonnull cp)
{
    cp->rendition = cp->saved_cursor.rendition;
    con_set_fg_color(cp, cp->saved_cursor.fg_color);
    con_set_bg_color(cp, cp->saved_cursor.bg_color);
    cp->flags.is_origin_mode = cp->saved_cursor.is_origin_mode;

    // The margins may have changed since the cursor was saved
    int y = cp->saved_cursor.y;
    if (cp->flags.is_origin_mode) {
        y = __max(__min(y, cp->margin_bottom - 1), cp->margin_top);
    }
    con_move_to(cp, cp->saved_cursor.x, y);
    cp->flags.is_wrap_pending = cp->saved_cursor.is_wrap_pending && cp->flags.is_auto_wrap;
}

// Scrolling is expensive because the CPU has to copy the whole screen. So if we
// have to scroll up by a line, then we look ahead in the output that we haven't
// processed yet and we scroll by all the lines that it is going to need in one go.
//
// This function returns how many more times the output is going to scroll the
// screen up by a line, assuming that the cursor is in column 'x' of the bottom
// line. A column past the right margin means that a wrap is pending. The caller
// scrolls by this many additional lines and places the cursor the same number of
// lines above the bottom line. The output then fills in the lines and the end result
// is the same as if we would have scrolled line by line.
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

    // The upcoming bytes may belong to an escape sequence
    if (!cp->emu->ops->is_plain_text(cp->emu)) {
        return 0;
    }

    while (p < cp->ahead_end && count < max_count) {
        const unsigned char ch = *p++;

        if (ch >= 0x20 && ch < 0x7f) {
            if (!cp->flags.is_auto_wrap) {
                x = __min(x + 1, max_x);
            }
            else {
                // The wrap happens when the next character is printed
                if (x > max_x) {
                    x = 0;
                    count++;
                }
                x++;
            }
        }
        else if (ch == '\n') {
            x = (cp->flags.is_newline_mode) ? 0 : __min(x, max_x);
            count++;
        }
        else if (ch == '\r') {
            x = 0;
        }
        else if (ch == '\t') {
            // A tab doesn't change anything if a wrap is pending
            if (x <= max_x) {
                x = __min(tabs_next(&cp->tabs, x, rect_width(cp->bounds)), max_x);
            }
        }
        else {
            break;
        }
    }

    return count;
}

// Scrolls the scroll region up because the cursor has moved to line 'y', which is
// below the bottom margin. 'x' is the new column of the cursor. Returns the new line
// of the cursor.
static int con_scroll_up_to_line(struct con* _Nonnull cp, int x, int y)
{
    const int max_y = cp->margin_bottom - 1;
    const int extra_lines = con_count_upcoming_scrolls(cp, x, max_y - cp->margin_top);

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
    cp->flags.is_wrap_pending = false;

    if (dx == 0 && dy == 0) {
        return;
    }
    
    // A margin only stops the cursor if it comes from inside of the scroll region or
    // from the other side of it. The cursor stops at the edge of the screen otherwise
    const bool is_above = cp->y < cp->margin_top;
    const bool is_below = cp->y >= cp->margin_bottom;
    const int min_x = 0;
    const int min_y = (is_above) ? 0 : cp->margin_top;
    const int max_x = cp->bounds.right - 1;
    const int max_y = (is_below) ? cp->bounds.bottom - 1 : cp->margin_bottom - 1;
    int x = cp->x + dx;
    int y = cp->y + dy;

    switch (mode) {
        case MOVE_CLAMP:
            x = __max(__min(x, max_x), min_x);
            y = __max(__min(y, max_y), min_y);
            break;

        case MOVE_AUTO_SCROLL:
            x = __max(__min(x, max_x), min_x);

            if (y < min_y) {
                if (!is_above) {
                    con_scroll_by(cp, 0, y - min_y);
                }
                y = min_y;
            }
            else if (y > max_y) {
                y = (is_below) ? max_y : con_scroll_up_to_line(cp, x, y);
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
// location. The position is relative to the top-left corner of the screen and the
// margins are ignored.
// \param cp the console
// \param x the X position
// \param y the Y position
void con_move_to(struct con* _Nonnull cp, int x, int y)
{
    cp->flags.is_wrap_pending = false;
    cp->x = __max(__min(x, cp->bounds.right - 1), 0);
    cp->y = __max(__min(y, cp->bounds.bottom - 1), 0);
}

// Same as con_move_to(), except that the position is relative to the top margin and
// that the cursor stays inside of the scroll region if origin mode is on.
void con_move_to_origin(struct con* _Nonnull cp, int x, int y)
{
    if (cp->flags.is_origin_mode) {
        y = __max(__min(y + cp->margin_top, cp->margin_bottom - 1), cp->margin_top);
    }
    con_move_to(cp, x, y);
}

// Sets the scroll region to the lines 'top' up to but not including 'bottom' and
// moves the cursor to the home position. Does nothing if the scroll region would be
// smaller than two lines.
void con_set_margins(struct con* _Nonnull cp, int top, int bottom)
{
    top = __max(top, cp->bounds.top);
    bottom = __min(bottom, cp->bounds.bottom);

    if (bottom - top >= 2) {
        cp->margin_top = top;
        cp->margin_bottom = bottom;
        con_move_to_origin(cp, 0, 0);
    }
}

// Turns origin mode on or off and moves the cursor to the new home position.
void con_set_origin_mode(struct con* _Nonnull cp, bool on)
{
    cp->flags.is_origin_mode = on;
    con_move_to_origin(cp, 0, 0);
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

// Moves the cursor to the first column of the next line and scrolls if necessary,
// because a character is about to be printed and a wrap is pending.
static void con_wrap(struct con* _Nonnull cp)
{
    int y = cp->y + 1;

    if (y == cp->margin_bottom) {
        // The cursor will be in column 1 once the character has been printed
        y = con_scroll_up_to_line(cp, 1, y);
    }
    else if (y >= cp->bounds.bottom) {
        // Below the scroll region: nothing scrolls
        y = cp->bounds.bottom - 1;
    }

    cp->flags.is_wrap_pending = false;
    cp->x = 0;
    cp->y = y;
}

// Maps the given Unicode code point to a glyph of the active font and prints it.
// The cursor stays on top of the character if this is the last column. It moves to
// the next line when the next character is printed. This way an application is able
// to print a character in the bottom right corner without scrolling the screen and
// a line feed after a full line doesn't produce an empty line.
// \param cp the console
// \param ch the code point
void con_print_char(struct con* _Nonnull cp, uint32_t ch)
{
    if (cp->flags.is_wrap_pending) {
        con_wrap(cp);
    }

    // The cursor position is always valid and inside the framebuffer
    if (cp->flags.is_insert_mode) {
        con_copy_rect(cp, rect_make(cp->x, cp->y, cp->bounds.right - 1, cp->y + 1), point_make(cp->x + 1, cp->y));
    }

    con_draw_char(cp, ch, cp->x, cp->y);

    if (cp->x < cp->bounds.right - 1) {
        cp->x++;
    }
    else {
        cp->flags.is_wrap_pending = cp->flags.is_auto_wrap;
    }
}

void con_print_text(struct con* _Nonnull cp, const unsigned char* _Nonnull chars, size_t nchars)
{
    while (nchars > 0) {
        size_t n = 1;

        // What comes after the next character. con_wrap() may scroll
        cp->ahead = &chars[1];

        if (cp->flags.is_insert_mode) {
            con_print_char(cp, *chars);
        }
        else {
            if (cp->flags.is_wrap_pending) {
                con_wrap(cp);
            }

            // Draw everything that fits on the line in one go
            n = __min(nchars, (size_t)(cp->bounds.right - cp->x));
            con_draw_text(cp, chars, n, cp->x, cp->y);

            cp->x += n;
            if (cp->x == cp->bounds.right) {
                cp->x--;
                cp->flags.is_wrap_pending = cp->flags.is_auto_wrap;
            }
        }

        chars += n;
        nchars -= n;
    }
}

void con_tab(struct con* _Nonnull cp)
{
    // We are already in the last column. Keep the pending wrap. Otherwise the next
    // character would overwrite the last one.
    if (cp->flags.is_wrap_pending) {
        return;
    }

    con_move_to(cp, tabs_next(&cp->tabs, cp->x, rect_width(cp->bounds)), cp->y);
}

// Tab function of terminals with fixed tab stops: there's one every 8 columns. A tab
// moves the cursor by a single column once it has reached the last tab stop. Note
// that con_count_upcoming_scrolls() doesn't know about this. So this function should
// only be used by emulators that don't support auto-wrap.
void con_tab_fixed(struct con* _Nonnull cp)
{
    const int last_stop = ((cp->bounds.right - 1) / 8) * 8;
    const int x = (cp->x < last_stop) ? (cp->x / 8 + 1) * 8 : cp->x + 1;

    con_move_to(cp, x, cp->y);
}

// Moves the cursor to the next line. It also moves to the first column if new line mode
// is on. This mode is on by default, because our applications end a line with just a
// line feed.
void con_linefeed(struct con* _Nonnull cp)
{
    con_move_by(cp, MOVE_AUTO_SCROLL, (cp->flags.is_newline_mode) ? -cp->x : 0, 1);
}

void con_backspace(struct con* _Nonnull cp)
{
    // BS only moves the cursor. It never changes the text, not even in insert mode
    if (cp->x > 0) {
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
    cp->flags.is_wrap_pending = false;

    nchars = __max(__min(nchars, cp->bounds.right - cp->x), 0);
    if (nchars == 0) {
        return;
    }

    con_copy_rect(cp, rect_make(cp->x + nchars, cp->y, cp->bounds.right, cp->y + 1), point_make(cp->x, cp->y));
    con_fill_rect(cp, rect_make(cp->bounds.right - nchars, cp->y, cp->bounds.right, cp->y + 1), ' ');
}

// Inserts 'nlines' blank lines at the cursor line. The cursor line and the
// lines below it move down and lines that move past the bottom margin are
// lost. Moves the cursor to the first column. Does nothing if the cursor is
// outside of the scroll region.
void con_insert_lines(struct con* _Nonnull cp, int nlines)
{
    if (cp->y < cp->margin_top || cp->y >= cp->margin_bottom) {
        return;
    }

    nlines = __max(__min(nlines, cp->margin_bottom - cp->y), 0);

    if (nlines > 0) {
        con_copy_rect(cp, rect_make(0, cp->y, cp->bounds.right, cp->margin_bottom - nlines), point_make(0, cp->y + nlines));
        con_fill_rect(cp, rect_make(0, cp->y, cp->bounds.right, cp->y + nlines), ' ');
    }
    con_move_to(cp, 0, cp->y);
}

// Deletes 'nlines' lines starting at the cursor line. The lines below them move
// up and blank lines are added at the bottom margin. Moves the cursor to the
// first column. Does nothing if the cursor is outside of the scroll region.
void con_delete_lines(struct con* _Nonnull cp, int nlines)
{
    if (cp->y < cp->margin_top || cp->y >= cp->margin_bottom) {
        return;
    }

    nlines = __max(__min(nlines, cp->margin_bottom - cp->y), 0);

    if (nlines > 0) {
        con_copy_rect(cp, rect_make(0, cp->y + nlines, cp->bounds.right, cp->margin_bottom), point_make(0, cp->y));
        con_fill_rect(cp, rect_make(0, cp->margin_bottom - nlines, cp->bounds.right, cp->margin_bottom), ' ');
    }
    con_move_to(cp, 0, cp->y);
}

// Decodes the given UTF-8 byte sequence and passes the resulting code points to
// the active terminal emulator. A character may span multiple writes. Invalid
// byte sequences are passed on as the replacement character.
static void con_write_bytes(struct con* _Nonnull cp, const unsigned char* _Nonnull chars, ssize_t nbytes)
{
    // Index based so that a buffer at the end of the address space can't make
    // an end pointer wrap around
    for (ssize_t i = 0; i < nbytes; i++) {
        const unsigned char by = chars[i];

        // Fast path for text: print all characters up to the next control or non-ASCII
        // character in one go
        if (by >= 0x20 && by < 0x7f && __utf8_state_isinitial(&cp->utf8) && cp->emu->ops->is_plain_text(cp->emu)) {
            ssize_t end = i + 1;

            while (end < nbytes && chars[end] >= 0x20 && chars[end] < 0x7f) {
                end++;
            }

            cp->ahead_end = &chars[nbytes];
            cp->emu->ops->put_text(cp->emu, &chars[i], end - i);
            i = end - 1;
            continue;
        }

        // Fast path for ASCII controls and escape sequences
        if (by < 0x80 && __utf8_state_isinitial(&cp->utf8)) {
            cp->ahead = &chars[i + 1];
            cp->ahead_end = &chars[nbytes];
            cp->emu->ops->put_char(cp->emu, by);
            continue;
        }

        // No look ahead because we may process 'by' twice
        cp->ahead = cp->ahead_end;

        for (;;) {
            const bool was_pending = !__utf8_state_isinitial(&cp->utf8);
            uint32_t ch;
            const int r = __utf8_decode(&cp->utf8, (const char*)&by, 1, &ch);

            if (r > 0) {
                cp->emu->ops->put_char(cp->emu, ch);
            }
            else if (r == __UTF8_INVALID) {
                cp->emu->ops->put_char(cp->emu, UNICODE_REPLACEMENT_CHAR);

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

    // The blink interval starts over
    cp->flags.is_cursor_on = cp->flags.is_cursor_visible;
}

void con_get_bounds(struct con* _Nonnull cp, tty_bounds_t* _Nonnull scr)
{
    scr->columns = cp->bounds.right;
    scr->rows = cp->bounds.bottom;
}
