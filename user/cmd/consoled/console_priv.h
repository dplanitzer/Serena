// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef console_priv_h
#define console_priv_h

#include <stdint.h>
#include <ext/__utf8.h>
#include <gd/gd.h>
#include "console.h"
#include "emu.h"
#include "font.h"
#include "geometry.h"
#include "tabs.h"


//
// Console/Terminal related reference documentation:
//
// <https://vt100.net/docs/vt510-rm/chapter4.html>
// <https://vt100.net/annarbor/aaa-ug/section6.html>
// <https://vt100.net/emu/dec_ansi_parser>
// <https://en.wikipedia.org/wiki/ANSI_escape_code>
// <https://en.wikipedia.org/wiki/VT52>
// <https://nvlpubs.nist.gov/nistpubs/Legacy/FIPS/fipspub86.pdf>
// <https://noah.org/python/pexpect/ANSI-X3.64.htm>
//


typedef enum color_type {
    COLOR_TYPE_RGB32,
    COLOR_TYPE_INDEX
} color_type_t;


// A color type
typedef struct color {
    color_type_t    tag;
    union {
        gd_rgb32_t  rgb32;
        int         index;
    }           u;
} color_t;


#define color_make_rgb32(__r, __g, __b) \
    ((color_t) {COLOR_TYPE_RGB32, { .rgb32 = GD_RGB32_MAKE(__r, __g, __b)}})


#define color_make_index(__idx) \
    ((color_t) {COLOR_TYPE_INDEX, { .index = __idx}})


// Unimplemented functionality:
//  VT100:
//      - answerback message
//      - (DECSCLM) animated vs non-animated scroll
//      - (DECCOLM) columns per line (80 vs 132)
//      - (KAM) keyboard action mode (questionable)
//      - (SRM) local echo
//      - (DECDHL) double-height line
//      - (DECSWL) single-width line
//      - (DECDWL) double-width line
//      - (MC) media copy
//      - (DECPEX) printer extent mode
//      - (DECPFF) print termination character
//      - (DECLL) keyboard indicator
//      - (SGR) dimmed, italic, blink and strikethrough are stored but not drawn
//
//  VT52:
//      - (ESC [) enter hold-screen mode
//      - (ESC \) exit hold-screen mode
//      - (ESC ^) auto print on
//      - (ESC _) auto print off
//      - (ESC W) print controller on
//      - (ESC X) print controller off
//      - (ESC V) print cursor line
//      - (ESC ]) print screen
//
//
// Serena specific control sequences (VT100 emulator):
//
//  CSI = Pw ; Ph ; Pf z    Switches to the display mode with a size of Pw x Ph pixels and
//                          the pixel format Pf. Pf is the number of a GD_COLOR_xxx or
//                          GD_RGB_xxx format, e.g. 3 for 8 colors. The screen is cleared
//                          and the size of the terminal changes. Ignored if there is no
//                          such display mode.
//  CSI = Pw ; Ph ; Pf ; 2 z
//                          Same, but the display mode is double buffered. This is for an
//                          application that takes over the screen: the console doesn't draw
//                          anything until another display mode is selected.
//  CSI = z                 Switches back to the display mode that the console has started
//                          with.


typedef enum move_mode {
    MOVE_CLAMP = 0,     // Insertion point movement stops at the top/bottom margin or at the edge of the screen if the insertion point is outside of the scroll region. No scrolling or auto-wrap is done.
    MOVE_AUTO_SCROLL    // Horizontal insertion pointer is clamped and vertical movement will scroll the scroll region up/down if the insertion pointer moves past the bottom/top margin
} move_mode_t;


// The values are chosen based on the ANSI EL command
typedef enum clear_line {
    CLEAR_LINE_TO_END = 0,          // Clear from the cursor position to the end of the line
    CLEAR_LINE_TO_BEGINNING = 1,    // Clear from the cursor position to the beginning of the line
    CLEAR_LINE_ALL = 2,             // Clear the whole line
} clear_line_t;


// The values are chosen based on the ANSI ED command
typedef enum clear_screen {
    CLEAR_SCREEN_TO_END = 0,            // Clear from the cursor position to the end of the screen
    CLEAR_SCREEN_TO_BEGINNING = 1,      // Clear from the cursor position to the beginning of the screen
    CLEAR_SCREEN_ALL = 2,               // Clear the whole screen
    CLEAR_SCREEN_ALL_AND_SCROLLBACK = 3 // Clear the whole screen and the scrollback buffer
} clear_screen_t;


// Character attributes/rendition state
typedef struct rendition {
    unsigned int    is_bold:1;
    unsigned int    is_dimmed:1;
    unsigned int    is_italic:1;
    unsigned int    is_underlined:1;
    unsigned int    is_blink:1;
    unsigned int    is_reverse:1;
    unsigned int    is_hidden:1;
    unsigned int    is_strikethrough:1;
} rendition_t;


// Saved cursor state:
// - cursor position
// - cursor attributes
// - origin mode
typedef struct saved_cursor {
    int                 x;
    int                 y;
    bool                is_wrap_pending;
    bool                is_origin_mode;
    color_t             bg_color;
    color_t             fg_color;
    rendition_t         rendition;
} saved_cursor_t;


// Printed in place of an invalid UTF-8 byte sequence
#define UNICODE_REPLACEMENT_CHAR    0xfffd


// Big enough to hold the longest possible terminal report message and the
// trailing NUL.
#define MAX_MESSAGE_LENGTH 32

#define ANSI_COLOR_COUNT    8

// The colors and the text cursor as they appear on the screen
struct display_state {
    gd_rgb32_t  clut[ANSI_COLOR_COUNT];
    gd_rgb32_t  cursor_color;
    int         cursor_x;
    int         cursor_y;
    bool        is_cursor_on;
};


// The console object. It is only used by the vcpu that draws the output and thus
// it doesn't need a lock.
struct con {
    struct emu* _Nonnull        emu;        // Active terminal emulator
    struct emu* _Nullable       emus;       // All emulators that have been used so far
    __utf8_state_t              utf8;       // UTF-8 decoder state of the output stream

    // Output that hasn't been processed yet. See con_count_upcoming_scrolls()
    const unsigned char* _Nullable ahead;
    const unsigned char* _Nullable ahead_end;

    int                         term_fd;    // Controller end of the terminal. Not owned by the console

    gd_device_t _Nullable       dev;
    gd_cmdpool_t _Nullable      cmdpool;
    gd_image_t _Nullable        framebuffer;    // NULL if it isn't mapped
    gd_image_data_t             pixels;
    int                         pixels_width;
    int                         pixels_height;
    int                         refresh_rate;   // In Hz
    gd_display_mode_t           initial_mode;   // The display mode that we've started with

    // One entry per line. Bit N is set if bitplane N may contain pixels that are 1 in
    // this line. The plane is known to be blank there if the bit is not set, which means
    // that there is no need to copy or erase it. Everyone who draws has to update this.
    uint8_t* _Nullable          line_planes;

    gd_image_t _Nullable        cursor_image;
    gd_sprite_t _Nullable       cursor_sprite;
    struct display_state        display;        // What we've last sent to the display. Valid if 'is_display_valid' is true
    
    color_t                     bg_color;
    color_t                     fg_color;
    rendition_t                 rendition;
    int                         line_height;    // In pixels
    int                         char_width;     // In pixels
    const struct font* _Nonnull font;       // Active font. Selected by the emulator
    struct tabs                 tabs;
    rect_t                      bounds;
    int                         margin_top;     // First line of the scroll region
    int                         margin_bottom;  // Line after the last line of the scroll region
    int                         x;
    int                         y;
    saved_cursor_t              saved_cursor;
    nanotime_t                  bell_off_time;  // When the current flash of the visual bell ends
    nanotime_t                  bell_next_time; // Bells before this time are ignored
    struct {
        unsigned int    is_auto_wrap:1;         // true if the cursor should move to the next line if printing a character would move it past the right margin
        unsigned int    is_wrap_pending:1;      // true if a character was printed in the last column. The cursor stays there and moves to the next line when the next character is printed
        unsigned int    is_insert_mode:1;       // true if insertion mode is active; false if replace mode is active
        unsigned int    is_origin_mode:1;       // true if line numbers are relative to the top margin and the cursor can not leave the scroll region
        unsigned int    is_newline_mode:1;      // true if a line feed moves the cursor to the first column of the next line; false if it stays in its column
        unsigned int    is_reverse_screen:1;    // true if the default foreground and background colors are swapped
        unsigned int    is_auto_repeat:1;       // true if a key repeats while it is held down. The input vcpu reads this
        unsigned int    is_app_keypad:1;        // true if the keypad should send escape sequences instead of characters. The input vcpu reads this
        unsigned int    is_app_cursor_keys:1;   // true if the VT100 cursor keys should send 'ESC O x' instead of 'ESC [ x'. The input vcpu reads this

        unsigned int    is_cursor_blinker_on:1; // true if the text cursor should blink. Visibility is a separate state
        unsigned int    is_cursor_visible:1;    // global text cursor visibility switch
        unsigned int    is_cursor_on:1;         // true if text cursor blinking mode is/was enabled and the cursor is currently turned on

        unsigned int    is_bell_on:1;           // true while the visual bell flashes the screen

        unsigned int    is_display_valid:1;     // true if 'display' is valid
    }                           flags;
};



// Returns 0 on success and -1 with errno set on failure.
extern int con_init_video(struct con* _Nonnull cp);
extern void con_deinit_video(struct con* _Nonnull cp);

// Switches to the display mode with the given size in pixels and pixel format
// (GD_COLOR_INDEX3, ...). Switches back to the mode that the console has started with if
// 'width' is 0. The new screen is blank. Nothing is drawn while the display mode is double
// buffered. Returns 0 on success and -1 with errno set on
// failure. The display mode doesn't change in this case. Only con_set_display_mode()
// should call this.
extern int con_switch_video(struct con* _Nonnull cp, int width, int height, gd_pixfmt_t format, bool is_double_buffered);

extern void con_set_fg_color(struct con* _Nonnull cp, color_t color);
extern void con_set_bg_color(struct con* _Nonnull cp, color_t color);

// Default colors
#define DEFAULT_FG_COLOR_INDEX  2   /* Green */
#define DEFAULT_BG_COLOR_INDEX  0   /* Black */

#define con_set_default_fg_color(__cp) \
    con_set_fg_color(__cp, color_make_index(DEFAULT_FG_COLOR_INDEX));

#define con_set_default_bg_color(__cp) \
    con_set_bg_color(__cp, color_make_index(DEFAULT_BG_COLOR_INDEX));

// Turns reverse screen mode on or off. The default foreground and background colors
// trade places on the whole screen, including the text that is already there.
extern void con_set_reverse_screen(struct con* _Nonnull cp, bool on);

// Rings the bell. This is a visual bell: it flashes the background of the screen.
extern void con_bell(struct con* _Nonnull cp);

extern void con_draw_char(struct con* _Nonnull cp, uint32_t ch, int x, int y);

// Draws 'nchars' ASCII characters next to each other. All of them must be inside of the
// screen.
extern void con_draw_text(struct con* _Nonnull cp, const unsigned char* _Nonnull chars, size_t nchars, int x, int y);
extern void con_copy_rect(struct con* _Nonnull cp, rect_t src, point_t dst);
extern void con_fill_rect(struct con* _Nonnull cp, rect_t rect, char ch);


extern int con_reset(struct con* _Nonnull cp);

// Switches to another display mode, see con_switch_video(). This changes the size of the
// terminal. It also clears the screen, resets the margins and the tab stops and moves the
// cursor to the home position. Does nothing if the display mode isn't available.
extern void con_set_display_mode(struct con* _Nonnull cp, int width, int height, int format, bool is_double_buffered);
extern void con_reset_rendition(struct con* _Nonnull cp);

extern void con_clear_screen(struct con* _Nonnull cp, clear_screen_t mode);
extern void con_clear_line(struct con* _Nonnull cp, int y, clear_line_t mode);
extern void con_save_cursor(struct con* _Nonnull cp);
extern void con_restore_cursor(struct con* _Nonnull cp);

// Turns auto-wrap on or off. Turning it off cancels a pending wrap.
extern void con_set_auto_wrap(struct con* _Nonnull cp, bool on);

// Moving the cursor cancels a pending wrap, even if the cursor ends up in the same
// position.
extern void con_move_to(struct con* _Nonnull cp, int x, int y);
extern void con_move_to_origin(struct con* _Nonnull cp, int x, int y);

extern void con_set_margins(struct con* _Nonnull cp, int top, int bottom);
extern void con_set_origin_mode(struct con* _Nonnull cp, bool on);
extern void con_move_by(struct con* _Nonnull cp, move_mode_t mode, int dx, int dy);

// Switches to the terminal emulator with the given name. May be called by the
// active emulator while it processes a character. Returns 0 on success and -1
// with errno set on failure. The active emulator doesn't change in this case.
extern int con_set_emu(struct con* _Nonnull cp, const char* _Nonnull name);

extern void con_post_report(struct con* _Nonnull cp, const char* msg);

extern void con_print_char(struct con* _Nonnull cp, uint32_t ch);

// Prints 'nchars' ASCII characters. Does the same as con_print_char(). 'chars' must point
// into the output that con_write() is processing, because a scroll looks ahead in it.
extern void con_print_text(struct con* _Nonnull cp, const unsigned char* _Nonnull chars, size_t nchars);

extern void con_tab(struct con* _Nonnull cp);
extern void con_tab_fixed(struct con* _Nonnull cp);
extern void con_linefeed(struct con* _Nonnull cp);
extern void con_backspace(struct con* _Nonnull cp);
extern void con_delete_char(struct con* _Nonnull cp);
extern void con_delete_chars(struct con* _Nonnull cp, int nchars);
extern void con_insert_lines(struct con* _Nonnull cp, int nlines);
extern void con_delete_lines(struct con* _Nonnull cp, int nlines);

#endif /* console_priv_h */
