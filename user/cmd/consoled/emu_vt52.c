// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "console_priv.h"
#include "keymap.h"
#include "vt52parse.h"
#include <stdlib.h>


// VT52 and VT52 with the Atari extensions
struct vt52 {
    struct emu  emu;
    vt52parse_t parser;
};


// Interprets the given byte as a C0 control character and either executes it or ignores it.
// \param vp the emulator
// \param ch the character
static void vt52_execute_c0(struct vt52* _Nonnull vp, unsigned char ch)
{
    struct con* cp = vp->emu.cp;

    switch (ch) {
        case 0x07:  // BEL (Bell)
            con_bell(cp);
            break;

        case 0x08:  // BS (Backspace)
            con_backspace(cp);
            break;

        case 0x09:  // HT (Tab)
            con_tab_fixed(cp);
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

static void vt52_esc_atari(struct vt52* _Nonnull vp, unsigned char ch)
{
    struct con* cp = vp->emu.cp;

    switch (ch) {
    case 'E':   // VT52+Atari: Clear screen
        con_move_to(cp, 0, 0);
        con_clear_screen(cp, CLEAR_SCREEN_ALL);
        break;

    case 'b':   // VT52+Atari: Set foreground color. Parameter byte is a character of which the lowest 4 bits are used to specify the color index
        con_set_fg_color(cp, color_make_index(vp->parser.params[0] & 0x07)); // XXX limited to 3 bits for now since we oly support 8 colors
        break;

    case 'c':   // VT52+Atari: Set background color. Parameter byte is a character of which the lowest 4 bits are used to specify the color index
        con_set_bg_color(cp, color_make_index(vp->parser.params[0] & 0x07)); // XXX limited to 3 bits for now since we oly support 8 colors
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
        con_set_auto_wrap(cp, true);
        break;

    case 'w':   // VT52+Atari: Auto-wrap off
        con_set_auto_wrap(cp, false);
        break;

    default:    // Ignore
        break;
    }
}

static void vt52_esc(struct vt52* _Nonnull vp, unsigned char ch)
{
    struct con* cp = vp->emu.cp;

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
            con_move_to_origin(cp, 0, 0);
            break;

        case 'Y': { // Direct cursor address
            const int y = vp->parser.params[0] - 040;
            const int x = vp->parser.params[1] - 040;

            // Y and X are treated differently: the cursor stays in its line if Y is
            // out of range and it moves to the last column if X is out of range.
            // See: <https://vt100.net/dec/ek-vt5x-op-001.pdf>
            con_move_to(cp, x, (y >= cp->bounds.top && y < cp->bounds.bottom) ? y : cp->y);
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

        case 'F':   // Enter graphics mode
            cp->font = &font_vt52_gfx;
            break;

        case 'G':   // Exit graphics mode
            cp->font = &font_vt100_us;
            break;

        case '=':   // Enter alternate keypad mode
            cp->flags.is_app_keypad = true;
            break;

        case '>':   // Exit alternate keypad mode
            cp->flags.is_app_keypad = false;
            break;

        case 'Z':   // Identify terminal type
            con_post_report(cp, "\033/K");  // VT52 without copier
            break;

        case '<':   // DECANM
            (void)con_set_emu(cp, "vt100");
            break;
            
        case '?':   // Alternate keypad mode echo back
            // Next byte is the character to print. Just ignore the ESC ?
            break;

        default:
            if (vp->emu.ops == &emu_vt52_atari_ops) {
                vt52_esc_atari(vp, ch);
            }
            break;
    }
}

static void vt52_parse_byte(void* _Nonnull arg, vt52parse_action_t action, unsigned char b)
{
    struct vt52* vp = arg;

    switch (action) {
        case VT52PARSE_ACTION_ESC_DISPATCH:
            vt52_esc(vp, b);
            break;

        case VT52PARSE_ACTION_EXECUTE:
            vt52_execute_c0(vp, b);
            break;

        case VT52PARSE_ACTION_PRINT:
            con_print_char(vp->emu.cp, b);
            break;

        default:    // Ignore
            break;
    }
}


static struct emu* _Nullable vt52_alloc(struct con* _Nonnull cp, const struct emu_ops* _Nonnull ops)
{
    struct vt52* vp = calloc(1, sizeof(struct vt52));

    if (vp == NULL) {
        return NULL;
    }

    vp->emu.ops = ops;
    vp->emu.cp = cp;
    vt52parse_init(&vp->parser, vt52_parse_byte, vp);

    return &vp->emu;
}

static struct emu* _Nullable vt52_create(struct con* _Nonnull cp)
{
    return vt52_alloc(cp, &emu_vt52_ops);
}

static struct emu* _Nullable vt52_atari_create(struct con* _Nonnull cp)
{
    return vt52_alloc(cp, &emu_vt52_atari_ops);
}

static void vt52_destroy(struct emu* _Nonnull ep)
{
    free(ep);
}

static void vt52_activate(struct emu* _Nonnull ep)
{
    struct vt52* vp = (struct vt52*)ep;
    struct con* cp = ep->cp;

    vt52parse_reset(&vp->parser);
    vp->parser.is_atari_extensions_enabled = (ep->ops == &emu_vt52_atari_ops) ? 1 : 0;

    cp->font = &font_vt100_us;
    cp->flags.is_insert_mode = false;
    con_set_auto_wrap(cp, false);
}

// C0 controls and ASCII characters go through the escape sequence parser. All
// other code points are printed if the parser is in its ground state and are
// ignored inside of an escape sequence. The C1 controls U+0080 - U+009F are not
// supported and ignored.
static void vt52_put_char(struct emu* _Nonnull ep, uint32_t ch)
{
    struct vt52* vp = (struct vt52*)ep;

    if (ch < 0x80) {
        vt52parse_do_state_change(&vp->parser, (unsigned char)ch);
    }
    else if (ch >= 0xa0 && vp->parser.state == VT52PARSE_STATE_GROUND) {
        con_print_char(ep->cp, ch);
    }
}

static void vt52_put_text(struct emu* _Nonnull ep, const unsigned char* _Nonnull chars, size_t nchars)
{
    con_print_text(ep->cp, chars, nchars);
}

static bool vt52_is_plain_text(const struct emu* _Nonnull ep)
{
    return ((const struct vt52*)ep)->parser.state == VT52PARSE_STATE_GROUND;
}

// The VT52 has cursor keys and a keypad with three blank keys. F1 - F3 stand in for
// the blank keys. The alternate keypad mode has no effect on the blank keys.
static size_t vt52_map_key(const struct emu* _Nonnull ep, char32_t ch, uint32_t flags, char* _Nonnull buf)
{
    const char kpch = emu_app_keypad_char(ep, ch, flags);

    if (kpch) {
        buf[0] = '\033';
        buf[1] = '?';
        buf[2] = kpch;
        return 3;
    }

    switch (ch) {
        case KEY_CHAR_CURSOR_UP:    return emu_key_seq(buf, "\033A");
        case KEY_CHAR_CURSOR_DOWN:  return emu_key_seq(buf, "\033B");
        case KEY_CHAR_CURSOR_RIGHT: return emu_key_seq(buf, "\033C");
        case KEY_CHAR_CURSOR_LEFT:  return emu_key_seq(buf, "\033D");
        case KEY_CHAR_F1:           return emu_key_seq(buf, "\033P");
        case KEY_CHAR_F2:           return emu_key_seq(buf, "\033Q");
        case KEY_CHAR_F3:           return emu_key_seq(buf, "\033R");
        default:                    return emu_key_char(buf, ch);
    }
}


const struct emu_ops emu_vt52_ops = {
    "vt52",
    vt52_create,
    vt52_destroy,
    vt52_activate,
    vt52_put_char,
    vt52_put_text,
    vt52_is_plain_text,
    vt52_map_key
};

const struct emu_ops emu_vt52_atari_ops = {
    "vt52-atari",
    vt52_atari_create,
    vt52_destroy,
    vt52_activate,
    vt52_put_char,
    vt52_put_text,
    vt52_is_plain_text,
    vt52_map_key
};
