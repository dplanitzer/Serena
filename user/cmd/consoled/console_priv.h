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
#include "font.h"
#include "geometry.h"
#include "tabs.h"
#include "vtparser.h"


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


typedef enum compat_mode {
    COMPAT_VT52 = 0,
    COMPAT_VT52_ATARI,
    COMPAT_VT100
} compat_mode_t;
#define COMPAT_ANSI COMPAT_VT100


// Unimplemented functionality:
//  VT100:
//      - bell
//      - answerback message
//      - (DECSCLM) animated vs non-animated scroll
//      - (DECSTBM) scroll region
//      - (DECOM) origin
//      - (DECCOLM) columns per line (80 vs 132)
//      - (DECSCNM) screen background
//      - (LNM) linefeed/new line mode
//      - (KAM) keyboard action mode (questionable)
//      - (DECARM) auto repeat mode
//      - (SRM) local echo
//      - (DECCKM) cursor key mode
//      - (DECKPAM) application key mode
//      - (DECKPNM) numeric keypad mode
//      - (SCS) select character set
//      - (DECDHL) double-height line
//      - (DECSWL) single-width line
//      - (DECDWL) double-width line
//      - (MC) media copy
//      - (DECPEX) printer extent mode
//      - (DECPFF) print termination character
//      - (DECALN) screen alignment display
//      - (DECLL) keyboard indicator
//
//  VT52:
//      - (ESC =) keypad character selection
//      - (ESC >) keypad character selection
//      - (ESC F) enter graphics mode
//      - (ESC G) exit graphics mode
//      - (ESC ^) auto print on
//      - (ESC _) auto print off
//      - (ESC W) print controller on
//      - (ESC X) print controller off
//      - (ESC V) print cursor line
//      - (ESC ]) print screen


typedef enum move_mode {
    MOVE_CLAMP = 0,     // Insertion point movement is restricted to the screen area. No scrolling our auto-wrap is done.
    MOVE_AUTO_WRAP,     // Move the insertion point to the beginning of the next line if it moves past the right margin and scroll the screen content up a line if it moves past the bottom margin
    MOVE_AUTO_SCROLL    // Horizontal insertion pointer is clamped and vertical movement will scroll the screen up/down if the insertion pointer moves past the bottom/top edge of the screen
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


// Gx character sets
enum charset {
    CHARSET_G0 = 0,
    CHARSET_G1 = 1,
    CHARSET_G2 = 2,
    CHARSET_G3 = 3,
    CHARSET_COUNT = 4
};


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
// - character set
// - origin mode
typedef struct saved_cursor {
    int                 gl;     // active character set for GL plane
    int                 x;
    int                 y;
    color_t             bg_color;
    color_t             fg_color;
    rendition_t         rendition;
} saved_cursor_t;


// Printed in place of an invalid UTF-8 byte sequence
#define UNICODE_REPLACEMENT_CHAR    0xfffd


// Big enough to hold the longest possible terminal report message and the
// trailing NUL.
#define MAX_MESSAGE_LENGTH 32


// The console object. It is only used by the vcpu that draws the output and thus
// it doesn't need a lock.
struct con {
    vtparser_t                  vtparser;
    __utf8_state_t              utf8;       // UTF-8 decoder state of the output stream

    // Output that hasn't been processed yet. See con_count_upcoming_scrolls()
    const unsigned char* _Nullable ahead;
    const unsigned char* _Nullable ahead_end;

    int                         term_fd;    // Controller end of the terminal. Not owned by the console

    gd_device_t _Nullable       dev;
    gd_cmdbuf_t _Nullable       cmdbuf;
    gd_image_t _Nullable        framebuffer;
    gd_image_data_t             pixels;
    int                         pixels_width;
    int                         pixels_height;
    gd_image_t _Nullable        cursor_image;
    gd_sprite_t _Nullable       cursor_sprite;
    
    color_t                     bg_color;
    color_t                     fg_color;
    rendition_t                 rendition;
    int                         line_height;    // In pixels
    int                         char_width;     // In pixels
    int                         gl;
    int                         gl_ss23;    // GL saved by SS2/SS3 code (< 0 -> no GL saved; >= 0 GL saved)
    const struct font* _Nonnull g[CHARSET_COUNT];
    struct tabs                 tabs;
    rect_t                      bounds;
    int                         x;
    int                         y;
    saved_cursor_t              saved_cursor;
    compat_mode_t               compat_mode;
    struct {
        unsigned int    is_auto_wrap:1;         // true if the cursor should move to the next line if printing a character would move it past the right margin
        unsigned int    is_insert_mode:1;       // true if insertion mode is active; false if replace mode is active

        unsigned int    is_cursor_blinker_on:1; // true if the text cursor should blink. Visibility is a separate state
        unsigned int    is_cursor_visible:1;    // global text cursor visibility switch
        unsigned int    is_cursor_on:1;         // true if text cursor blinking mode is/was enabled and the cursor is currently turned on
    }                           flags;
};



// Returns 0 on success and -1 with errno set on failure.
extern int con_init_video(struct con* _Nonnull cp);
extern void con_deinit_video(struct con* _Nonnull cp);

extern void con_set_fg_color(struct con* _Nonnull cp, color_t color);
extern void con_set_bg_color(struct con* _Nonnull cp, color_t color);

#define con_set_default_fg_color(__cp) \
    con_set_fg_color(__cp, color_make_index(2)); /* Green */

#define con_set_default_bg_color(__cp) \
    con_set_bg_color(__cp, color_make_index(0)); /* Black */

extern void con_update_cursor(struct con* _Nonnull cp);

extern void con_draw_char(struct con* _Nonnull cp, uint32_t ch, int x, int y);
extern void con_copy_rect(struct con* _Nonnull cp, rect_t src, point_t dst);
extern void con_fill_rect(struct con* _Nonnull cp, rect_t rect, char ch);


extern int con_reset(struct con* _Nonnull cp);
extern void con_reset_rendition(struct con* _Nonnull cp);

extern void con_clear_screen(struct con* _Nonnull cp, clear_screen_t mode);
extern void con_clear_line(struct con* _Nonnull cp, int y, clear_line_t mode);
extern void con_save_cursor(struct con* _Nonnull cp);
extern void con_restore_cursor(struct con* _Nonnull cp);
extern void con_move_to(struct con* _Nonnull cp, int x, int y);
extern void con_move_by(struct con* _Nonnull cp, move_mode_t mode, int dx, int dy);
extern void con_set_compat_mode(struct con* _Nonnull cp, compat_mode_t mode);
extern void vt52_parse_byte(struct con* _Nonnull cp, vt52parse_action_t action, unsigned char b);
extern void vt100_parse_byte(struct con* _Nonnull cp, vt500parse_action_t action, unsigned char b);

extern void con_post_report(struct con* _Nonnull cp, const char* msg);

extern void con_print_char(struct con* _Nonnull cp, uint32_t ch);
extern void con_bell(struct con* _Nonnull cp);
extern void con_tab(struct con* _Nonnull cp);
extern void con_linefeed(struct con* _Nonnull cp);
extern void con_backspace(struct con* _Nonnull cp);
extern void con_delete_char(struct con* _Nonnull cp);
extern void con_delete_chars(struct con* _Nonnull cp, int nchars);
extern void con_insert_lines(struct con* _Nonnull cp, int nlines);
extern void con_delete_lines(struct con* _Nonnull cp, int nlines);


//
// Text Cursors
//
extern const uint16_t block4x8_plane0[];
extern const uint16_t block4x8_plane1[];
extern const int block4x8_width;
extern const int block4x8_height;

extern const uint16_t block4x4_plane0[];
extern const uint16_t block4x4_plane1[];
extern const int block4x4_width;
extern const int block4x4_height;

#endif /* console_priv_h */
