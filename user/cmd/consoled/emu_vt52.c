// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "console_priv.h"


// Interprets the given byte as a C0 control character and either executes it or ignores it.
// \param cp the console
// \param ch the character
static void vt52_execute_c0(struct con* _Nonnull cp, unsigned char ch)
{
    switch (ch) {
        case 0x07:  // BEL (Bell)
            con_bell(cp);
            break;

        case 0x08:  // BS (Backspace)
            con_backspace(cp);
            break;

        case 0x09:  // HT (Tab)
            con_tab(cp);
            break;

        case 0x0a:  // LF (Line Feed)
            con_linefeed(cp);
            break;

        case 0x0d:  // CR (Carriage Return)
            con_move_to(cp, 0, cp->y);
            break;
            
        default:    // Ignore
            break;
    }
}

static void vt52_esc_atari(struct con* _Nonnull cp, unsigned char ch)
{
    switch (ch) {
    case 'E':   // VT52+Atari: Clear screen
        con_move_to(cp, 0, 0);
        con_clear_screen(cp, CLEAR_SCREEN_ALL);
        break;

    case 'b':   // VT52+Atari: Set foreground color. Parameter byte is a character of which the lowest 4 bits are used to specify the color index
        con_set_fg_color(cp, color_make_index(cp->vtparser.vt52.params[0] & 0x07)); // XXX limited to 3 bits for now since we oly support 8 colors
        break;

    case 'c':   // VT52+Atari: Set background color. Parameter byte is a character of which the lowest 4 bits are used to specify the color index
        con_set_bg_color(cp, color_make_index(cp->vtparser.vt52.params[0] & 0x07)); // XXX limited to 3 bits for now since we oly support 8 colors
        break;

    case 'd':   // VT52+Atari: Clear to start of screen
        con_clear_screen(cp, CLEAR_SCREEN_TO_BEGINNING);
        break;

    case 'e':   // VT52+Atari: Show cursor
        cp->flags.is_cursor_visible = true;
        break;

    case 'f':   // VT52+Atari: Hide cursor
        cp->flags.is_cursor_visible = false;
        break;

    case 'j':   // VT52+Atari: Save cursor
        con_save_cursor(cp);
        break;

    case 'k':   // VT52+Atari: Restore cursor
        con_restore_cursor(cp);
        break;

    case 'l':   // VT52+Atari: Clear line and move cursor to the left margin
        con_clear_line(cp, cp->y, CLEAR_LINE_ALL);
        con_move_to(cp, 0, cp->y);
        break;

    case 'o':   // VT52+Atari: Clear to start of line
        con_clear_line(cp, cp->y, CLEAR_LINE_TO_BEGINNING);
        break;

    case 'p':   // VT52+Atari: Reverse On
        cp->rendition.is_reverse = 1;
        break;

    case 'q':   // VT52+Atari: Reverse Off
        cp->rendition.is_reverse = 0;
        break;

    case 'v':   // VT52+Atari: Auto-wrap on
        cp->flags.is_auto_wrap = true;
        break;

    case 'w':   // VT52+Atari: Auto-wrap off
        cp->flags.is_auto_wrap = false;
        break;

    default:    // Ignore
        break;
    }
}

static void vt52_esc(struct con* _Nonnull cp, unsigned char ch)
{
    switch (ch) {
        case 'A':   // Cursor up
            con_move_by(cp, MOVE_CLAMP, 0, -1);
            break;

        case 'B':   // Cursor down
            con_move_by(cp, MOVE_CLAMP, 0, 1);
            break;

        case 'C':   // Cursor right
            con_move_by(cp, MOVE_CLAMP, 1, 0);
            break;

        case 'D':   // Cursor left
            con_move_by(cp, MOVE_CLAMP, -1, 0);
            break;

        case 'H':   // Cursor home
            con_move_to(cp, 0, 0);
            break;

        case 'Y': { // Direct cursor address
            const int y = cp->vtparser.vt52.params[0] - 040;
            const int x = cp->vtparser.vt52.params[1] - 040;

            // Y and X are treated differently. See: <https://vt100.net/dec/ek-vt5x-op-001.pdf>
            if (y >= cp->bounds.top && y < cp->bounds.bottom) {
                con_move_to(cp, x, y);
            }
        }
            break;

        case 'I':   // Reverse linefeed 
            con_move_by(cp, MOVE_AUTO_SCROLL, 0, -1);
            break;

        case 'K':   // Erase to end of line
            con_clear_line(cp, cp->y, CLEAR_LINE_TO_END);
            break;

        case 'J':   // Erase to end of screen
            con_clear_screen(cp, CLEAR_SCREEN_TO_END);
            break;

        case 'Z':   // Identify terminal type
            con_post_report(cp, "\033/K");  // VT52 without copier
            break;

        case '<':   // DECANM
            con_set_compat_mode(cp, COMPAT_ANSI);
            break;
            
        case '?':   // Alternate keypad mode echo back
            // Next byte is the character to print. Just ignore the ESC ?
            break;

        default:
            if (cp->compat_mode == COMPAT_VT52_ATARI) {
                vt52_esc_atari(cp, ch);
            }
            break;
    }
}

void vt52_parse_byte(struct con* _Nonnull cp, vt52parse_action_t action, unsigned char b)
{
    switch (action) {
        case VT52PARSE_ACTION_ESC_DISPATCH:
            vt52_esc(cp, b);
            break;

        case VT52PARSE_ACTION_EXECUTE:
            vt52_execute_c0(cp, b);
            break;

        case VT52PARSE_ACTION_PRINT:
            con_print_char(cp, b);
            break;

        default:    // Ignore
            break;
    }
}
