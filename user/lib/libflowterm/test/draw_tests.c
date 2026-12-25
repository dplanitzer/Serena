// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <flowterm.h>
#include <errno.h>
#include <stdbool.h>
#include <ext/nanotime.h>
#include <serena/clock.h>


static void wait_key(void)
{
    ft_puts("\nPress any key to continue");
    ft_flush();
    (void)ft_getchar(0);
}


// Expected: each line shows the named style/color. Background colors must be
// visible (bug: fg was used for bg). No stray 'm' characters after indexed or
// RGB colors. The last line must still be bold + underlined + red (FT_IGNORE
// with no colors must not reset the style).
void style_test(int argc, char *argv[])
{
    static const struct {
        ft_textstyle_t  style;
        const char*     name;
    } styles[] = {
        {FT_BOLD, "bold"},
        {FT_DIM, "dim"},
        {FT_ITALIC, "italic"},
        {FT_UNDERLINE, "underline"},
        {FT_BOLD, "ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789"},
        {FT_BOLD, "abcdefghijklmnopqrstuvwxyz !#$%&*+-/<=>?@[]{}"},
        {FT_UNDERLINE, "ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789"},
        {FT_UNDERLINE, "abcdefghijklmnopqrstuvwxyz !#$%&*+-/<=>?@[]{}"},
        {FT_BOLD | FT_UNDERLINE, "bold and underline"},
        {FT_BOLD | FT_UNDERLINE | FT_INVERSE, "bold, underline and inverse"},
        {FT_BLINK, "blink"},
        {FT_INVERSE, "inverse"},
        {FT_STRIKETHROUGH, "strikethrough"},
        {FT_BOLD | FT_UNDERLINE | FT_RESET_UNDERLINE, "bold (underline added, then reset)"},
        {0, NULL}
    };
    ft_color_t idx_fg = {FT_COLOR_MODEL_INDEXED, {.index = 202}};
    ft_color_t idx_bg = {FT_COLOR_MODEL_INDEXED, {.index = 21}};
    ft_color_t rgb_fg = {FT_COLOR_MODEL_RGB, {.rgb = {255, 255, 0, 0}}};
    ft_color_t rgb_bg = {FT_COLOR_MODEL_RGB, {.rgb = {128, 0, 128, 0}}};

    ft_cls();

    for (int i = 0; styles[i].name; i++) {
        ft_style(FT_RESET | styles[i].style, NULL, NULL);
        ft_puts(styles[i].name);
        ft_resetstyle();
        ft_putc('\n');
    }

    ft_style(FT_RESET, &ft_ansi_white, &ft_ansi_blue);
    ft_puts("ANSI white on blue");
    ft_resetstyle();
    ft_putc('\n');

    ft_bgcolor(&ft_ansi_red);
    ft_puts("ANSI default on red (ft_bgcolor)");
    ft_resetstyle();
    ft_putc('\n');

    ft_style(FT_RESET, &idx_fg, &idx_bg);
    ft_puts("indexed 202 on 21");
    ft_resetstyle();
    ft_putc('\n');

    ft_style(FT_RESET, &rgb_fg, &rgb_bg);
    ft_puts("RGB yellow on purple");
    ft_resetstyle();
    ft_putc('\n');

    // Longest possible style sequence (bug: overflowed the 64 byte buffer)
    ft_style(FT_RESET | 0x1fe | 0x1fa00, &rgb_fg, &rgb_bg);
    ft_puts("all styles and resets + RGB colors");
    ft_resetstyle();
    ft_putc('\n');

    ft_style(FT_RESET | FT_BOLD | FT_UNDERLINE, &ft_ansi_red, NULL);
    ft_style(FT_IGNORE, NULL, NULL);
    ft_puts("still bold, underlined and red");
    ft_resetstyle();
    ft_putc('\n');

    wait_key();
}


// Expected:
// - line 1: exactly 8 '-' followed by '|'
// - line 2: exactly 16 '=' followed by '|'
// - line 3: exactly 5 '*' followed by '|'
// - a vertical line of 4 '#' with a '|' to the right of its last character
// - a 6x3 block of '.'
// - rectangles: 10x4 (+), 2x2 (+), 5x3 (hflat) and 5x5 (vflat)
// - nothing drawn for the 1x5 and 5x1 rectangles: only the '<' markers
void lines_test(int argc, char *argv[])
{
    ft_cls();

    // Leave junk in the work buffer first
    ft_style(FT_RESET | FT_BOLD, &ft_ansi_default, &ft_ansi_default);
    ft_resetstyle();

    ft_moveto(1, 1);
    ft_hline('-', 8);
    ft_putc('|');

    ft_moveto(1, 2);
    ft_hline('=', 16);
    ft_putc('|');

    ft_moveto(1, 3);
    ft_hline('*', 5);
    ft_putc('|');

    ft_moveto(1, 5);
    ft_vline('#', 4);
    ft_putc('|');

    ft_moveto(5, 5);
    ft_fillrect('.', 6, 3);

    ft_moveto(1, 10);
    ft_drawrect(&ft_rectstyle_plus, 10, 4);

    ft_moveto(13, 10);
    ft_drawrect(&ft_rectstyle_plus, 2, 2);

    ft_moveto(17, 10);
    ft_drawrect(&ft_rectstyle_hflat, 5, 3);

    ft_moveto(24, 10);
    ft_drawrect(&ft_rectstyle_vflat, 5, 5);

    ft_moveto(31, 10);
    ft_drawrect(&ft_rectstyle_plus, 1, 5);
    ft_putc('<');

    ft_moveto(34, 10);
    ft_drawrect(&ft_rectstyle_plus, 5, 1);
    ft_putc('<');

    // Narrowest possible rectangle with left and right edges
    ft_moveto(41, 10);
    ft_drawrect(&ft_rectstyle_plus, 2, 4);

    // Expected: 'abc' in a single line, starting in column 3
    ft_moveto(4, 16);
    ft_putc('b');
    ft_move(-2, 0);
    ft_putc('a');
    ft_movetox(5);
    ft_putc('c');

    ft_moveto(1, 17);
    wait_key();
}


// Expected: ft_getchar(FT_NONBLOCKING) returns 0 while no key is pressed
// (bug: it returned EOF). Pressing a key prints its code. Exit with 'q'.
// Expected on a terminal with auto-wrap:
// - 'top' in the first line and 'X' in each corner: the screen has not scrolled
// - a full line of '=' in line 3, directly followed by 'no empty line' in line 4
// - a full line of '-' in line 6 and 'wrapped' in line 7
// - a full line of '.' in line 9 with a '<' in the last column
void wrap_test(int argc, char *argv[])
{
    int w, h;

    ft_screensize(&w, &h);
    ft_cls();
    ft_autowrap(FT_ON);

    ft_puts("Xtop");
    ft_moveto(w, 1);
    ft_putc('X');
    ft_moveto(1, h);
    ft_putc('X');
    ft_moveto(w, h);
    ft_putc('X');

    ft_moveto(1, 3);
    ft_hline('=', w);
    ft_puts("\nno empty line");

    ft_moveto(1, 6);
    ft_hline('-', w);
    ft_puts("wrapped");

    // Moving the cursor cancels the wrap
    ft_moveto(1, 9);
    ft_hline('.', w);
    ft_moveto(w, 9);
    ft_putc('<');

    ft_moveto(1, 11);
    wait_key();
}


// Expected: a frame around the whole screen. A '#' line, a block of '.' and a small
// rectangle, all of them directly next to each other in the last column inside of the
// frame's right edge. The screen doesn't scroll.
// Then: the same things without a frame in the last column of the screen.
void frame_test(int argc, char *argv[])
{
    int w, h;

    ft_screensize(&w, &h);

    for (int i = 0; i < 2; i++) {
        const int right = (i == 0) ? w - 1 : w;

        ft_cls();
        if (i == 0) {
            ft_drawrect(&ft_rectstyle_plus, w, h);
        }

        ft_moveto(right, 3);
        ft_vline('#', 4);

        ft_moveto(right - 4, 8);
        ft_fillrect('.', 5, 3);

        ft_moveto(right - 5, 12);
        ft_drawrect(&ft_rectstyle_plus, 6, 5);

        ft_moveto(right - 1, 18);
        ft_drawrect(&ft_rectstyle_plus, 2, 4);

        ft_moveto(3, 4);
        wait_key();
    }
}


// Requires TERM=vt100 and a 80 columns wide screen. Switches the terminal to VT52
// mode and back.
// Expected: the lines 1 to 3 end with 'ok'. The two '^' in line 5 are directly below
// the two '|' in line 4.
void vt52_test(int argc, char *argv[])
{
    ft_cls();
    ft_puts("\033[?2l");

    // The line is out of range: moves to the column and stays in the same line
    ft_puts("\033Y  1 column only:\033Y~4ok");

    // BS inside of an escape sequence is executed and doesn't cancel the sequence:
    // moves left and then right
    ft_puts("\033Y! 2 control character in ESC: o\033\bCk");

    ft_puts("\033Y\" 3 DEL is ignored: o\177k");

    // The last tab stop is column 73. A tab moves by one column after that
    ft_puts("\033Y# 4 tab:\033Y#h| |");
    ft_puts("\033Y$ 5\033Y$f\t^\t^");

    ft_puts("\033<");
    ft_autowrap(FT_ON);
    ft_moveto(1, 7);
    wait_key();
}


// Requires TERM=vt100. Switches the terminal to VT52 mode and back.
// Expected: each line shows the symbols that are named at its start. The bars go
// down like a staircase. The last line shows 'ABC abc'.
void vt52_gfx_test(int argc, char *argv[])
{
    ft_cls();
    ft_puts("\033[?2l");

    ft_puts("solid rectangle:      \033Fa\033G\n\n");
    ft_puts("1/ 3/ 5/ 7/:          \033Fb c d e\033G\n\n");
    ft_puts("1/8 1/4 3/8 1/2:      \033Fb| bx c| bv\033G\n\n");
    ft_puts("5/8 3/4 7/8:          \033Fd| cx e|\033G\n\n");
    ft_puts("degrees, +/-, divide: \033Ff g j\033G\n\n");
    ft_puts("right, down arrow:    \033Fh k\033G\n\n");
    ft_puts("line of dots:         \033Fiiiiiiii\033G\n\n");
    ft_puts("bars 0 to 7:          \033Flmnopqrs\033G\n\n");
    ft_puts("subscripts 0 to 9:    \033FXtXuXvXwXxXyXzX{X|X}\033G\n\n");
    ft_puts("paragraph:            \033F~\033G\n\n");
    ft_puts("ABC abc:              \033FABC\033G abc\n");

    ft_puts("\033<");
    ft_autowrap(FT_ON);
    wait_key();
}


// Requires TERM=vt100. Expected on the first page:
// 1 ok
// 2 the upper half of a box, drawn with lines
// 3 '#' and not a pound sign
// 4 a horizontal line and not 'qqq'
// 5 ok
//
// The second page shows a single line of text in the normal style. It must not go away
// before a key is pressed. The third page is filled with 'E's.
void vt100_test(int argc, char *argv[])
{
    ft_cls();

    ft_puts("\033[1;1H1 DEL is ignored: o\177k");
    ft_puts("\033[2;1H2 graphics from ROM: \033(2lqqqk\033(B");
    ft_puts("\033[3;1H3 standard from ROM: \033)1\016#\017\033)B");

    // DECSC saves the special graphics set in G0
    ft_puts("\033[4;1H4 saved character set: \033(0\0337\033(B\0338qqq\033(B");

    // Moves back to the 'k' and inserts the 'o'
    ft_puts("\033[5;1H5 BS in insert mode: k\033[4h\bo\033[4l");
    ft_moveto(1, 7);
    wait_key();

    // DECTST resets the terminal
    ft_puts("\033[7mreverse\033[2;1yThe terminal was reset");
    wait_key();

    // DECALN
    ft_puts("\033#8");
    wait_key();
    ft_cls();
}


// Requires TERM=vt100. Expected: every graphics character matches its description. The
// box has no gaps and is divided into four parts.
void vt100_gfx_test(int argc, char *argv[])
{
    static const char* const names[] = {
        "diamond", "checkerboard", "HT", "FF", "CR", "LF", "degrees", "plus/minus",
        "NL", "VT", "lower-right corner", "upper-right corner", "upper-left corner",
        "lower-left corner", "crossing lines", "line, scan 1", "line, scan 3",
        "line, scan 5", "line, scan 7", "line, scan 9", "left T", "right T",
        "bottom T", "top T", "vertical bar", "less or equal", "greater or equal",
        "pi", "not equal", "pound sign", "centered dot"
    };

    ft_cls();
    for (int i = 0; i < 31; i++) {
        ft_moveto((i / 16) * 26 + 1, i % 16 + 1);
        printf("%c \033(0%c\033(B %s", '`' + i, '`' + i, names[i]);
    }

    ft_puts("\033(0");
    ft_puts("\033[3;56Hlqqqwqqqk\033[4;56Hx   x   x\033[5;56Htqqqnqqqu");
    ft_puts("\033[6;56Hx   x   x\033[7;56Hmqqqvqqqj\033[9;56Hooopppqqqrrrsss");
    ft_puts("\033(B");
    ft_moveto(1, 18);
    wait_key();
}


// Requires TERM=vt100. Expected on the pages:
// 1 a staircase of 4 words, then 'five' and 'left' in the first column
// 2 many short lines scroll by. Each one starts where the line above it ends and
//   continues in the first column after it has reached the right margin
// 3 green screen with black text and a black cursor. Red text stays red. The screen
//   flashes grey once and is green again after that
// 4 back to a black screen with green text
void vt100_modes_test(int argc, char *argv[])
{
    // New line mode off
    ft_cls();
    ft_puts("\033[20lone\ntwo\nthree\nfour\r\n\033[20hfive\nleft\n");
    wait_key();

    ft_puts("\033[20l");
    for (int i = 0; i < 200; i++) {
        ft_puts("ab\n");
    }
    ft_puts("\033[20h");
    wait_key();

    // Reverse screen
    ft_cls();
    ft_puts("normal \033[31mred\033[39m \033[7mreverse\033[0m\n");
    ft_puts("\033[?5h\007");
    wait_key();
    ft_puts("\033[?5l");
    wait_key();
}


// Requires TERM=vt100. The scroll region are the lines 3 - 10. The lines 'above' and
// 'below' must never move or change. Expected on the pages:
// 1 'line 24' - 'line 30' and an empty line between 'above' and 'below'
// 2 'first', 'line 24', 'inserted', 'line 25' - 'line 29'. '<3' in the line of 'first'
//   and '<10' in the line of 'line 29'
// 3 'home' in the line of 'first', 'last' in the line of 'line 29' and 'ok' below 'below'
// 4 numbers scroll by on the whole screen
void vt100_scroll_test(int argc, char *argv[])
{
    ft_cls();
    ft_puts("\033[2;1Habove\033[11;1Hbelow");

    // Scrolling up
    ft_puts("\033[3;10r\033[3;1H");
    for (int i = 1; i <= 30; i++) {
        printf("line %d\n", i);
    }
    ft_moveto(1, 13);
    wait_key();

    // Scrolling down, inserting a line. Inserting and deleting lines outside of the
    // scroll region does nothing
    ft_puts("\033[3;1H\033Mfirst");
    ft_puts("\033[5;1H\033[Linserted");
    ft_puts("\033[2;1H\033[M\033[11;1H\033[L");
    // The cursor stops at the margins
    ft_puts("\033[6;20H\033[99A<3\033[6;20H\033[99B<10");
    ft_moveto(1, 13);
    wait_key();

    // Origin mode: line numbers are relative to the scroll region and the cursor can't
    // leave it. DECSC and DECRC save and restore the mode
    ft_puts("\033[?6h\033[1;30Hhome\033[99;30Hlast\033[?6l");
    ft_puts("\033[12;1H\0337\033[?6h\0338ok");
    ft_moveto(1, 13);
    wait_key();

    // Default is the whole screen
    ft_puts("\033[r\033[99;1H");
    for (int i = 1; i <= 100; i++) {
        printf("%d\n", i);
    }
    wait_key();
}


// Expected (consoled): the background flashes grey
// - once
// - then twice per second at most, for about 5 seconds, while numbers scroll by. The
//   text color doesn't change
// - the background is black again at the end
void bell_test(int argc, char *argv[])
{
    nanotime_t delay;

    ft_puts("One bell\n\007");
    wait_key();

    nanotime_from_ms(&delay, 20);
    ft_putc('\n');
    for (int i = 0; i < 250; i++) {
        printf("%d\007\n", i);
        ft_flush();
        clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    }
    wait_key();
}


void getchar_nb_test(int argc, char *argv[])
{
    nanotime_t delay;
    int zeros = 0;

    nanotime_from_ms(&delay, 250);

    puts("Exit with 'q'\n");

    for (;;) {
        const int ch = ft_getchar(FT_NONBLOCKING);

        if (ch == 0) {
            zeros++;
            if ((zeros % 8) == 0) {
                printf("no char (0) x %d\n", zeros);
            }
            clock_sleep(CLOCK_MONOTONIC, 0, &delay);
        }
        else if (ch == EOF) {
            printf("EOF with errno: %d\n", errno);
            break;
        }
        else if (ch == 'q') {
            break;
        }
        else {
            printf("CHAR: 0x%x\n", ch);
        }
    }
}
