// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _FLOWTERM_H
#define _FLOWTERM_H 1

#include <ext/stdio.h>

// Event types
#define FT_EVT_EOF              0
#define FT_EVT_CHAR             1
#define FT_EVT_MOUSE_UP         2
#define FT_EVT_MOUSE_DOWN       3
#define FT_EVT_MOUSE_DRAG       4
#define FT_EVT_MOUSE_MOVE       5
#define FT_EVT_MOUSE_WHEEL      6
#define FT_EVT_REPORT           7
#define FT_EVT_INVALID_REPORT   8


// Event masks
#define FT_MSK_CHAR             (1u << (unsigned int)FT_EVT_CHAR)
#define FT_MSK_MOUSE_UP         (1u << (unsigned int)FT_EVT_MOUSE_UP)
#define FT_MSK_MOUSE_DOWN       (1u << (unsigned int)FT_EVT_MOUSE_DOWN)
#define FT_MSK_MOUSE_DRAG       (1u << (unsigned int)FT_EVT_MOUSE_DRAG)
#define FT_MSK_MOUSE_MOVE       (1u << (unsigned int)FT_EVT_MOUSE_MOVE)
#define FT_MSK_REPORT           (1u << (unsigned int)FT_EVT_REPORT)
#define FT_MSK_INVALID_REPORT   (1u << (unsigned int)FT_EVT_INVALID_REPORT)

#define FT_ANY_CHAR             (FT_MSK_CHAR)
#define FT_ANY_MOUSE            (FT_MSK_MOUSE_UP | FT_MSK_MOUSE_DOWN | FT_MSK_MOUSE_DRAG | FT_MSK_MOUSE_MOVE)
#define FT_ANY_REPORT           (FT_MSK_REPORT | FT_MSK_INVALID_REPORT)
#define FT_ANY                  (FT_ANY_CHAR | FT_ANY_MOUSE | FT_ANY_REPORT)


// Max parameters for a terminal report event
#define FT_MAX_REPORT_PARAMS    8


// ft_getevent() / ft_getchar() flags
#define FT_NONBLOCKING  1
#define FT_PEEK         2


// ft_mousecntl() mask
#define FT_ENABLED      1
#define FT_MOTION       2


struct ft_char_data {
    unsigned int	unicode;
};

struct ft_mouse_data {
    int	x;
	int	y;
	int button_number;
    int modifiers;
};

struct ft_report_data {
    char            first_char;
    char            last_char;
    unsigned short  param[FT_MAX_REPORT_PARAMS];
};

typedef struct ft_event {
    int  type;
	union {
        struct ft_char_data		character;
        struct ft_mouse_data	mouse;
        struct ft_report_data   report;
	}   data;
} ft_event_t;


// Mouse button numbers
#define FT_MOUSE_BUTTON_LEFT    0
#define FT_MOUSE_BUTTON_MIDDLE  1
#define FT_MOUSE_BUTTON_RIGHT   2
#define FT_MOUSE_WHEEL_UP       64
#define FT_MOUSE_WHEEL_DOWN     65
#define FT_MOUSE_WHEEL_LEFT     66
#define FT_MOUSE_WHEEL_RIGHT    67


// Mouse modifier flags
#define FT_MODIFIER_SHIFT   4
#define FT_MODIFIER_ALT     8
#define FT_MODIFIER_CTRL    16
#define FT_MODIFIER_MASK    (FT_MODIFIER_SHIFT | FT_MODIFIER_ALT | FT_MODIFIER_CTRL)


// Function keys are reported as code points from this range of the Unicode private use
// area. Text never generates them: flowterm replaces them with U+FFFD
#define FT_CHAR_FUNCTION_FIRST  0xf700
#define FT_CHAR_FUNCTION_LAST   0xf8ff

// Unicode PUA code points for function keys
#define FT_CHAR_BACKSPACE       0x08
#define FT_CHAR_TAB             0x09
#define FT_CHAR_LF              0x0a
#define FT_CHAR_CR              0x0d
#define FT_CHAR_ESCAPE          0x1b
#define FT_CHAR_CURSOR_UP       0xf700
#define FT_CHAR_CURSOR_DOWN     0xf701
#define FT_CHAR_CURSOR_LEFT     0xf702
#define FT_CHAR_CURSOR_RIGHT    0xf703
#define FT_CHAR_FKEY_F1         0xf704
#define FT_CHAR_FKEY_F2         0xf705
#define FT_CHAR_FKEY_F3         0xf706
#define FT_CHAR_FKEY_F4         0xf707
#define FT_CHAR_FKEY_F5         0xf708
#define FT_CHAR_FKEY_F6         0xf709
#define FT_CHAR_FKEY_F7         0xf70a
#define FT_CHAR_FKEY_F8         0xf70b
#define FT_CHAR_FKEY_F9         0xf70c
#define FT_CHAR_FKEY_F10        0xf70d
#define FT_CHAR_FKEY_F11        0xf70e
#define FT_CHAR_FKEY_F12        0xf70f
#define FT_CHAR_FKEY_F13        0xf710
#define FT_CHAR_FKEY_F14        0xf711
#define FT_CHAR_FKEY_F15        0xf712
#define FT_CHAR_FKEY_F16        0xf713
#define FT_CHAR_FKEY_F17        0xf714
#define FT_CHAR_FKEY_F18        0xf715
#define FT_CHAR_FKEY_F19        0xf716
#define FT_CHAR_FKEY_F20        0xf717
#define FT_CHAR_INSERT          0xf727
#define FT_CHAR_DELETE          0xf728  // Delete Forward
#define FT_CHAR_HOME            0xf729
#define FT_CHAR_BEGIN           0xf72a
#define FT_CHAR_END             0xf72b
#define FT_CHAR_PAGE_UP         0xf72c
#define FT_CHAR_PAGE_DOWN       0xf72d

// Unicode PUA code points for application mode keypad keys. Note that the keys PF1 - PF4
// of DEC terminals are reported as F1 - F4 and not as FT_CHAR_KEYPAD_PFx
#define FT_CHAR_KEYPAD_PF1      0xf750
#define FT_CHAR_KEYPAD_PF2      0xf751
#define FT_CHAR_KEYPAD_PF3      0xf752
#define FT_CHAR_KEYPAD_PF4      0xf753
#define FT_CHAR_KEYPAD_7        0xf754
#define FT_CHAR_KEYPAD_8        0xf755
#define FT_CHAR_KEYPAD_9        0xf756
#define FT_CHAR_KEYPAD_MINUS    0xf757
#define FT_CHAR_KEYPAD_4        0xf758
#define FT_CHAR_KEYPAD_5        0xf759
#define FT_CHAR_KEYPAD_6        0xf75a
#define FT_CHAR_KEYPAD_COMMA    0xf75b
#define FT_CHAR_KEYPAD_1        0xf75c
#define FT_CHAR_KEYPAD_2        0xf75d
#define FT_CHAR_KEYPAD_3        0xf75e
#define FT_CHAR_KEYPAD_ENTER    0xf75f
#define FT_CHAR_KEYPAD_0        0xf760
#define FT_CHAR_KEYPAD_PERIOD   0xf761
#define FT_CHAR_KEYPAD_MUL      0xf762
#define FT_CHAR_KEYPAD_DIV      0xf763
// 0xf764 - 0xf767 are used by key maps. Terminals send ordinary characters for them


// Keypad modes
#define FT_KEYPAD_NUMERIC   0   // Default mode - send standard ASCII characters for keypad keys
#define FT_KEYPAD_APP_MODE  1   // Send FT_CHAR_KEYPAD_XXX characters for keypad keys


// Terminal capabilities
#define FT_CAP_STYLE        0x01    // Text styles
#define FT_CAP_COLOR        0x02    // Foreground and background color
#define FT_CAP_CURSOR       0x04    // Show/hide the cursor
#define FT_CAP_AUTOWRAP     0x08    // Turn auto-wrap on/off
#define FT_CAP_SAVE         0x10    // Save/restore the cursor
#define FT_CAP_INSERT_MODE  0x20    // Insert mode
#define FT_CAP_KEYPAD       0x40    // Keypad application mode
#define FT_CAP_MOUSE        0x80    // Mouse events
#define FT_CAP_REPORT       0x100   // Reports the cursor position and the status


// Terminal status codes
#define FT_OK   0


// Cursor control options
#define FT_OFF  0
#define FT_ON   1


// Ignore text style
#define FT_IGNORE           0

// Reset text style and colors back to plain and default
#define FT_RESET            0x1

// Add a text style
#define FT_BOLD             0x2 
#define FT_DIM              0x4
#define FT_ITALIC           0x8
#define FT_UNDERLINE        0x10
#define FT_BLINK            0x20
#define FT_INVERSE          0x40
#define FT_HIDDEN           0x80
#define FT_STRIKETHROUGH    0x100

// Remove a text style
#define FT_RESET_BOLD_DIM       0x200 
#define FT_RESET_ITALIC         0x800
#define FT_RESET_UNDERLINE      0x1000
#define FT_RESET_BLINK          0x2000
#define FT_RESET_INVERSE        0x4000
#define FT_RESET_HIDDEN         0x8000
#define FT_RESET_STRIKETHROUGH  0x10000

typedef unsigned int ft_textstyle_t;


// Fixed ANSI color codes
#define FT_ANSI_BLACK   0
#define FT_ANSI_RED     1
#define FT_ANSI_GREEN   2
#define FT_ANSI_YELLOW  3
#define FT_ANSI_BLUE    4
#define FT_ANSI_MAGENTA 5
#define FT_ANSI_CYAN    6
#define FT_ANSI_WHITE   7
#define FT_ANSI_DEFAULT 9   // Reset foreground/background color to the default color value


// Color models
#define FT_COLOR_MODEL_ANSI     0   // 8 fixed colors (see FT_ANSI_XXX definitions)
#define FT_COLOR_MODEL_INDEXED  1   // 256 entry color palette: 0-15 standard and bright ANSI colors; 16-231 6x6x6 color cube; 232-255 grey scale map from dark grey to nearly white
#define FT_COLOR_MODEL_RGB      2   // 16.8 million colors

typedef struct ft_color24 {
    unsigned char   r;
    unsigned char   g;
    unsigned char   b;
    unsigned char   x;
} ft_color24_t;


// Terminal color description
typedef struct ft_color {
    int     model;
    union {
        int             ansi;
        int             index;
        ft_color24_t    rgb;
    }       color;
} ft_color_t;


// Fixed ANSI colors
extern const ft_color_t ft_ansi_black;
extern const ft_color_t ft_ansi_red;
extern const ft_color_t ft_ansi_green;
extern const ft_color_t ft_ansi_yellow;
extern const ft_color_t ft_ansi_blue;
extern const ft_color_t ft_ansi_magenta;
extern const ft_color_t ft_ansi_cyan;
extern const ft_color_t ft_ansi_white;
extern const ft_color_t ft_ansi_default;    // Reset foreground/background color to the default color value


// Structure used to define the characters that ft_drawrect() should use to draw
// a rectangle outline.
typedef struct rectstyle {
    unsigned int top_left;
    unsigned int top;
    unsigned int top_right;
    unsigned int right;
    unsigned int bottom_right;
    unsigned int bottom;
    unsigned int bottom_left;
    unsigned int left;
} ft_rectstyle;


//
// Note the flowterm takes control of the provided input/output stream. An
// important implication of this is that you should _not_ call fd_cntl() on those
// streams to change their configuration/state. Call the corresponding flowterm
// functions instead so that flowterm can manage configuration and state changes
// correctly.
//
// Contexts: a context holds everything that flowterm knows about a terminal. Every
// function ft_xxx() has a version ft_ctx_xxx() that takes a context. The functions
// without a context use the default context, which is connected to termin and termout.
// Most programs only need the default context.
//
// Concurrency: a context may only be used by one vcpu at a time. Different vcpus may
// use different contexts at the same time. However this doesn't make it possible to share
// a terminal: two contexts that are connected to the same terminal don't know about each
// other and their output gets mixed up. Only one context should read from a terminal.
//
// Buffering:
// * Terminal input: not buffered and turns off buffering on the provided input
//                   stream. flowterm doesn't read past the end of the event that it
//                   is waiting for. Input that follows it stays in the terminal and
//                   is available to other processes, e.g. a child process.
// * Terminal output: does not change buffering on the provided stream. It is
//                    your responsibility to configure the buffering mode as
//                    needed before or after you pass the stream to ft_settermout()
//                    or ft_init().
//
// Coordinates: all coordinates are 1-based.
//
// Terminal types: the TERM environment variable tells flowterm what kind of terminal
// it is talking to: vt05, vt52, vt52-atari or vt100. flowterm only outputs plain
// text if TERM isn't set, if it doesn't know the terminal or if the output isn't
// connected to a terminal. Cursor movement, clearing the screen and the drawing
// functions work with all terminals. The functions for styles, colors, cursor
// visibility, auto-wrap, save/restore, insert mode, keypad mode and mouse events do
// nothing if the terminal doesn't support them. Use ft_hascap() to find out what the
// terminal supports. Keypad mode, mouse events and reports also require that the input
// is connected to a terminal.
//


struct ft_ctx;
typedef struct ft_ctx* ft_ctx_t;

// The default context. You have to call ft_init() before you use it.
extern struct ft_ctx __ft_default_ctx;
#define FT_DEFAULT_CTX  (&__ft_default_ctx)


// Initializes flowterm. Call this function before you call any other flowterm
// function. Pass 0 for 'flags' for now. 
extern int ft_init(unsigned int flags);

// Frees all resources used by flowterm and resets the terminal back to its
// default configuration. Call this function before exiting your app.
extern void ft_cleanup(void);

// Resets the terminal back to its default configuration: blocking input, mouse
// tracking off, numeric keypad mode, replace mode, auto-wrap on, cursor on and
// default style and colors. You may continue to use flowterm after this call. Call
// this function if e.g. a child process has terminated unexpectedly and may have
// left the terminal in an unknown state.
extern void ft_ctx_reset(ft_ctx_t _Nonnull ctx);
#define ft_reset() \
ft_ctx_reset(FT_DEFAULT_CTX)


// Creates a context that reads events from 'infile' and writes to 'outfile'. Pass NULL
// for 'infile' if you only want to write to the terminal. The context doesn't change the
// state of the terminal. There is no need to call ft_init() first. Returns NULL and sets
// errno if the context can not be created. E.g. because 'infile' isn't backed by a file
// descriptor.
extern ft_ctx_t _Nullable ft_ctx_create(FILE* _Nullable infile, FILE* _Nonnull outfile);

// Frees the context. Doesn't close its streams and doesn't change the state of the
// terminal. Call ft_ctx_reset() first if you want to reset it. Don't pass the default
// context to this function.
extern void ft_ctx_destroy(ft_ctx_t _Nullable ctx);

// Returns the output stream of the context. Use it with the stdio functions to write text
// to the terminal.
extern FILE* _Nonnull ft_ctx_out(ft_ctx_t _Nonnull ctx);


// Input stream of the default context
extern FILE* _Nonnull   termin;

// Output stream of the default context
extern FILE* _Nonnull   termout;


// Sets the terminal input of the default context to 'stream' and returns 0 on success.
// Returns -1 if the provided stream is not compatible with flowterm. The default terminal
// input stream is stdin. Note that the provided stream should be backed by a
// file descriptor.
extern int ft_settermin(FILE* _Nonnull stream);

// Sets the terminal output of the default context to 'stream' and returns 0 on success.
// Returns -1 if the provided stream is not compatible with flowterm. The default terminal
// output stream is stdout.
extern int ft_settermout(FILE* _Nonnull stream);

// Returns a value > 0 if terminal output is actually connected to a terminal
// and a value == 0 if the output is connected to something else like a file
// or pipe.
extern int ft_ctx_isterm(ft_ctx_t _Nonnull ctx);
#define ft_isterm() \
ft_ctx_isterm(FT_DEFAULT_CTX)

// Returns a value > 0 if the terminal that is connected to the terminal output
// supports all of the FT_CAP_XXX capabilities 'caps' and 0 otherwise. No
// capabilities are supported if the output isn't connected to a terminal.
extern int ft_ctx_hascap(ft_ctx_t _Nonnull ctx, unsigned int caps);
#define ft_hascap(caps) \
ft_ctx_hascap(FT_DEFAULT_CTX, caps)

// Discards all pending terminal input: the events that flowterm has queued up and
// the input that is still buffered in the terminal driver.
extern void ft_ctx_discard(ft_ctx_t _Nonnull ctx);
#define ft_discard() \
ft_ctx_discard(FT_DEFAULT_CTX)

// Flush all buffered output to the terminal.
#define ft_ctx_flush(ctx) \
fflush(ft_ctx_out(ctx))
#define ft_flush() \
fflush(termout)


// Returns the status of the terminal. FT_OK is returned if the connection to
// the terminal works and there is actually a terminal on the other side.
// Otherwise a suitable code is returned. A code < 0 indicates a connection
// problem (see errno for more detailed error info) and a code > FT_OK indicates
// a problem with the terminal itself. Returns -1 with errno set to ENOTSUP if the
// terminal isn't able to report its status.
extern int ft_ctx_status(ft_ctx_t _Nonnull ctx);
#define ft_status() \
ft_ctx_status(FT_DEFAULT_CTX)


// Configures the generation of mouse events. Mouse event generation may be
// turned on or off. It is turned off by default. Turning mouse event generation
// on will cause the console to show a mouse cursor. Additionally allows you to
// control whether mouse motion events should be generated or not. Mouse motion
// events are turned off by default and only mouse clicks are registered. 
extern unsigned int ft_ctx_mousecntl(ft_ctx_t _Nonnull ctx, unsigned int mask);
#define ft_mousecntl(mask) \
ft_ctx_mousecntl(FT_DEFAULT_CTX, mask)

// Configures the keypad mode based on 'mode'.
extern void ft_ctx_keypadmode(ft_ctx_t _Nonnull ctx, int mode);
#define ft_keypadmode(mode) \
ft_ctx_keypadmode(FT_DEFAULT_CTX, mode)


// Blocks the caller until a character, mouse or terminal report event arrives.
// Specify the FT_NONBLOCKING option if the function should return without
// blocking if no events are available. The function returns -1 and errno is set
// to EAGAIN in this case.
// 'mask' controls which kinds of events the function will wait for. The event
// record is returned in 'evt'.
// The terminal input is expected to be UTF-8 encoded. A character event is generated
// once all bytes of the character have arrived and it stores the character as a UTF-32
// code point. An invalid byte sequence generates the character U+FFFD. A character that
// has only arrived in part counts as not available in non-blocking mode. The next call
// continues with it.
// AN EOF event is returned if either the current input stream is not valid
// or the underlying stream read operation has encountered an EOF condition. 
extern int ft_ctx_getevent(ft_ctx_t _Nonnull ctx, unsigned int mask, unsigned int flags, ft_event_t* _Nonnull evt);
#define ft_getevent(mask, flags, evt) \
ft_ctx_getevent(FT_DEFAULT_CTX, mask, flags, evt)

// Returns the next available character as a UTF-32 code point. Blocks the caller
// until a character is available if FT_NONBLOCKING is not specified. If it is specified
// and no character is available then 0 is returned. Returns EOF if an error
// has occurred. Note that the caller is blocked until a character event is
// available. If e.g. mouse events are enabled and a mouse event is pending then
// this mouse event is internally discarded and ft_getchar() continues to wait
// until a character event becomes available.
// This function returns EOF and sets errno to 0 if it encounters an EOF condition.
extern int ft_ctx_getchar(ft_ctx_t _Nonnull ctx, unsigned int flags);
#define ft_getchar(flags) \
ft_ctx_getchar(FT_DEFAULT_CTX, flags)


// Returns the current cursor position. Returns 0 on success and -1 if the terminal
// didn't report the position. errno is ENOTSUP if the terminal isn't able to do
// this. The position is set to (1, 1) in this case.
extern int ft_ctx_curpos(ft_ctx_t _Nonnull ctx, int* _Nonnull x, int* _Nonnull y);
#define ft_curpos(x, y) \
ft_ctx_curpos(FT_DEFAULT_CTX, x, y)

// Returns the size of the terminal screen.
extern void ft_ctx_screensize(ft_ctx_t _Nonnull ctx, int* _Nonnull width, int* _Nonnull height);
#define ft_screensize(width, height) \
ft_ctx_screensize(FT_DEFAULT_CTX, width, height)


// Clears the screen and moves the cursor to the home position (1, 1).
extern void ft_ctx_cls(ft_ctx_t _Nonnull ctx);
#define ft_cls() \
ft_ctx_cls(FT_DEFAULT_CTX)


// Saves/restores the current text cursor position, text style, text foreground
// and background colors.
extern void ft_ctx_save(ft_ctx_t _Nonnull ctx);
#define ft_save() \
ft_ctx_save(FT_DEFAULT_CTX)
extern void ft_ctx_restore(ft_ctx_t _Nonnull ctx);
#define ft_restore() \
ft_ctx_restore(FT_DEFAULT_CTX)


// Shows or hides the terminal text cursor. Use FT_ON toshow it and FT_OFF to
// hide it.
extern void ft_ctx_cursor(ft_ctx_t _Nonnull ctx, int op);
#define ft_cursor(op) \
ft_ctx_cursor(FT_DEFAULT_CTX, op)

// Selects insert (FT_ON) or replace mode (FT_OFF). Note that ft_init() selects
// replace mode by default.
extern void ft_ctx_insertmode(ft_ctx_t _Nonnull ctx, int op);
#define ft_insertmode(op) \
ft_ctx_insertmode(FT_DEFAULT_CTX, op)

// Enables auto-wrap (FT_ON) or disables it (FT_OFF).
extern void ft_ctx_autowrap(ft_ctx_t _Nonnull ctx, int op);
#define ft_autowrap(op) \
ft_ctx_autowrap(FT_DEFAULT_CTX, op)


// Moves the cursor to the home location, which is (1, 1).
extern void ft_ctx_home(ft_ctx_t _Nonnull ctx);
#define ft_home() \
ft_ctx_home(FT_DEFAULT_CTX)

// Moves the text cursor to the specified absolute position (x, y). Note that
// cursor coordinates are 1-based.
extern void ft_ctx_moveto(ft_ctx_t _Nonnull ctx, int x, int y);
#define ft_moveto(x, y) \
ft_ctx_moveto(FT_DEFAULT_CTX, x, y)

// Moves the text cursor to the specified column in the current row. Note that
// cursor coordinates are 1-based.
extern void ft_ctx_movetox(ft_ctx_t _Nonnull ctx, int x);
#define ft_movetox(x) \
ft_ctx_movetox(FT_DEFAULT_CTX, x)

// Moves the text cursor by 'dx' and 'dy' cells. A negative 'dy' moves the
// cursor up and a negative 'dx' moves the cursor to the left. Note that cursor
// coordinates are 1-based.
extern void ft_ctx_move(ft_ctx_t _Nonnull ctx, int dx, int dy);
#define ft_move(dx, dy) \
ft_ctx_move(FT_DEFAULT_CTX, dx, dy)


// Applies the text style 'style', the foreground color 'fg' and the background
// color 'bg' to the current text style state of the terminal. If FT_RESET is
// specified then the current text style is first reset back to the defaults.
// After that all non-reset text styles are applied and finally all reset styles
// are applied. A color which is passed as NULL remains unchanged. You can change
// the text color(s) without changing the text style by specifying FT_IGNORE for
// the text style.
extern void ft_ctx_style(ft_ctx_t _Nonnull ctx, ft_textstyle_t style, const ft_color_t* _Nullable fg, const ft_color_t* _Nullable bg);
#define ft_style(style, fg, bg) \
ft_ctx_style(FT_DEFAULT_CTX, style, fg, bg)

// Convenience macro to reset the text style back to plain with default
// foreground and background colors.
#define ft_ctx_resetstyle(ctx) \
ft_ctx_style(ctx, FT_RESET, NULL, NULL)
#define ft_resetstyle() \
ft_ctx_resetstyle(FT_DEFAULT_CTX)

// Changes the text style only.
#define ft_ctx_textstyle(ctx, style) \
ft_ctx_style(ctx, style, NULL, NULL)
#define ft_textstyle(style) \
ft_ctx_textstyle(FT_DEFAULT_CTX, style)

// Convenience macro to just change the foreground color.
#define ft_ctx_fgcolor(ctx, clr_ptr) \
ft_ctx_style(ctx, FT_IGNORE, clr_ptr, NULL)
#define ft_fgcolor(clr_ptr) \
ft_ctx_fgcolor(FT_DEFAULT_CTX, clr_ptr)

// Convenience macro to just change the background color.
#define ft_ctx_bgcolor(ctx, clr_ptr) \
ft_ctx_style(ctx, FT_IGNORE, NULL, clr_ptr)
#define ft_bgcolor(clr_ptr) \
ft_ctx_bgcolor(FT_DEFAULT_CTX, clr_ptr)


// Note that ft_vline(), ft_fillrect(), ft_clearrect() and ft_drawrect() ask the
// terminal for the current cursor position. They need to know whether they draw in
// the last column of the screen. A terminal without FT_CAP_REPORT isn't able to tell.
// Don't draw in the last column with these functions in this case.

// Draws a horizontal line of length 'count' from left to right, starting at the
// current cursor position. 'ch' is the character that should be used to draw
// the line. No line is drawn if 'ch' is 0 or 'count' is <= 0.
extern void ft_ctx_hline(ft_ctx_t _Nonnull ctx, unsigned int ch, int count);
#define ft_hline(ch, count) \
ft_ctx_hline(FT_DEFAULT_CTX, ch, count)

// Similar to hline(), but draws a vertical line from top to bottom.
extern void ft_ctx_vline(ft_ctx_t _Nonnull ctx, unsigned int ch, int count);
#define ft_vline(ch, count) \
ft_ctx_vline(FT_DEFAULT_CTX, ch, count)


// Fills a rectangle with the character 'ch'. The top-left corner of the rectangle
// is at the current cursor position, 'width' is the width and 'height' is the
// height of the rectangle.
extern void ft_ctx_fillrect(ft_ctx_t _Nonnull ctx, unsigned int ch, int width, int height);
#define ft_fillrect(ch, width, height) \
ft_ctx_fillrect(FT_DEFAULT_CTX, ch, width, height)

// Clears a rectangular area by filling it with the ' ' (space) character.
extern void ft_ctx_clearrect(ft_ctx_t _Nonnull ctx, int width, int height);
#define ft_clearrect(width, height) \
ft_ctx_clearrect(FT_DEFAULT_CTX, width, height)


// Draw top and bottom edges with '-', left and right edges with '|' and all
// corners with '-';
extern const ft_rectstyle ft_rectstyle_hflat;

// Draw top and bottom edges with '-', left and right edges with '|' and all
// corners with '|';
extern const ft_rectstyle ft_rectstyle_vflat;

// Draw top and bottom edges with '-', left and right edges with '|' and all
// corners with '+';
extern const ft_rectstyle ft_rectstyle_plus;


// Draws the outline of a rectangle. The top-left corner of the rectangle is
// given by the current cursor position, 'width' is its width and 'height' its
// height. 'style' specifies the drawing style that should be used. Nothing is
// drawn if 'width' or 'height' is less than 2.
extern void ft_ctx_drawrect(ft_ctx_t _Nonnull ctx, const ft_rectstyle* _Nonnull style, int width, int height);
#define ft_drawrect(style, width, height) \
ft_ctx_drawrect(FT_DEFAULT_CTX, style, width, height)


// The following functions write to the default context. Use ft_ctx_out() and the stdio
// functions to write to another context.

// Writes 'nbytes' from 'buf' to the terminal and returns the number of bytes
// actually written.
#define ft_write(buf, nbytes) \
fwrite(buf, 1, nbytes, termout)

// Writes the string 'str' to the terminal and returns the number of characters
// actually written. Note that this function behaves like fputs() and thus it
// does not implicitly append a newline at the end of the string.
#define ft_puts(str) \
fputs(str, termout)

// Writes the character 'ch' to the terminal.
#define ft_putc(ch) \
putc(ch, termout)

// Writes a formatted C string to the terminal. Supports all printf() format
// specifiers including floating-point related ones.
#define ft_printf(format, ...) \
fprintf(termout, format, __VA_ARGS__)

#define ft_vprintf(format, ap) \
vfprintf(termout, format, ap)

// Writes a formatted C string to the terminal. Only non-floating-point related
// format specifiers are supported.
#define ft_iprintf(format, ...) \
fiprintf(termout, format, __VA_ARGS__)

#define ft_viprintf(format, ap) \
vfiprintf(termout, format, ap)

#endif /* _FLOWTERM_H */
