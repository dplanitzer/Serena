// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "console_priv.h"
#include "keymap.h"
#include "vt500parse.h"
#include <ext/stdio.h>
#include <stdlib.h>


// Gx character sets
enum charset {
    CHARSET_G0 = 0,
    CHARSET_G1 = 1,
    CHARSET_G2 = 2,
    CHARSET_G3 = 3,
    CHARSET_COUNT = 4
};


struct vt100 {
    struct emu                  emu;
    vt500parse_t                parser;

    const struct font* _Nonnull g[CHARSET_COUNT];
    int                         gl;         // Active character set for the GL plane
    int                         gl_ss23;    // GL saved by SS2/SS3 code (< 0 -> no GL saved; >= 0 GL saved)
    const struct font* _Nonnull saved_g[CHARSET_COUNT]; // Gx saved by DECSC
    int                         saved_gl;   // GL saved by DECSC
};


// Makes the character set 'gl' the active one. Cancels a pending single shift.
static void vt100_set_gl(struct vt100* _Nonnull vp, int gl)
{
    vp->gl = gl;
    vp->gl_ss23 = -1;
    vp->emu.cp->font = vp->g[gl];
}

static void vt100_save_charsets(struct vt100* _Nonnull vp)
{
    for (int i = 0; i < CHARSET_COUNT; i++) {
        vp->saved_g[i] = vp->g[i];
    }
    // A single shift isn't saved
    vp->saved_gl = (vp->gl_ss23 >= 0) ? vp->gl_ss23 : vp->gl;
}

static void vt100_restore_charsets(struct vt100* _Nonnull vp)
{
    for (int i = 0; i < CHARSET_COUNT; i++) {
        vp->g[i] = vp->saved_g[i];
    }
    vt100_set_gl(vp, vp->saved_gl);
}

static void vt100_reset_charsets(struct vt100* _Nonnull vp)
{
    vp->g[CHARSET_G0] = &font_vt100_us;
    vp->g[CHARSET_G1] = &font_vt100_uk;
    vp->g[CHARSET_G2] = &font_vt100_uk;
    vp->g[CHARSET_G3] = &font_vt100_ldcs;
    vt100_set_gl(vp, CHARSET_G0);
    vt100_save_charsets(vp);
}

// Resets the modes, attributes, character sets and tab stops, then clears the
// screen and homes the cursor.
static void vt100_reset(struct vt100* _Nonnull vp)
{
    struct con* cp = vp->emu.cp;

    con_reset(cp);
    vt100_reset_charsets(vp);
    con_clear_screen(cp, CLEAR_SCREEN_ALL_AND_SCROLLBACK);
}


static bool has_private_use_char(struct vt100* _Nonnull vp, char ch)
{
    return vp->parser.num_intermediate_chars > 0 && vp->parser.intermediate_chars[0] == ch;
}

// Returns the private parameter marker ('<', '=', '>' or '?') of the current
// CSI sequence; 0 if there is none. The parser collects the marker as the first
// intermediate character.
static int get_csi_private_marker(struct vt100* _Nonnull vp)
{
    const vt500parse_t* p = &vp->parser;
    const unsigned char ch = (p->num_intermediate_chars > 0) ? p->intermediate_chars[0] : 0;

    return (ch >= 0x3c && ch <= 0x3f) ? ch : 0;
}

// Returns true if the current sequence has intermediate characters (0x20 -
// 0x2F). The private marker of a CSI sequence doesn't count.
static bool has_intermediate_chars(struct vt100* _Nonnull vp)
{
    const vt500parse_t* p = &vp->parser;

    for (int i = 0; i < p->num_intermediate_chars; i++) {
        if (p->intermediate_chars[i] >= 0x20 && p->intermediate_chars[i] <= 0x2f) {
            return true;
        }
    }
    return false;
}

static int get_csi_parameter(struct vt100* _Nonnull vp, int def_value)
{
    const int val = (vp->parser.num_params > 0) ? vp->parser.params[0] : 0;
    return (val > 0) ? val : def_value;
}

static int get_nth_csi_parameter(struct vt100* _Nonnull vp, int idx, int def_value)
{
    const int val = (vp->parser.num_params > idx) ? vp->parser.params[idx] : 0;
    return (val > 0) ? val : def_value;
}


// Interprets the given byte as a C0/C1 control character and either executes it or ignores it.
// \param vp the emulator
// \param ch the character
static void vt100_execute_c0(struct vt100* _Nonnull vp, unsigned char ch)
{
    struct con* cp = vp->emu.cp;

    switch (ch) {
        case 0x05:  // ENQ (Transmit answerback message)
            con_post_report(cp, "");
            // XXX allow the user to set an answerback message
            break;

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
        case 0x0b:  // VT (Vertical Tab)
        case 0x0c:  // FF (Form Feed)
            con_linefeed(cp);
            break;

        case 0x0d:  // CR (Carriage Return)
            con_move_to(cp, 0, cp->y);
            break;
            
        case 0x0e:  // SO (Shift Out)
            vp->gl = CHARSET_G1;
            cp->font = vp->g[vp->gl];
            break;

        case 0x0f:  // SI (Shift In)
            vp->gl = CHARSET_G0;
            cp->font = vp->g[vp->gl];
            break;
#if 0            
        // XXX Not supported by VT100 (VT200 thing)
        case 0x84:  // IND (Index)
            con_move_by(cp, MOVE_AUTO_SCROLL, 0, 1);
            break;

        case 0x85:  // NEL (Next Line)
            con_move_by(cp, MOVE_AUTO_SCROLL, -cp->x, 1);
            break;

        case 0x88:  // HTS (Horizontal Tabulation Set)
            tabs_insert(&cp->tabs, cp->x);
            break;

        case 0x8d:  // RI (Reverse Line Feed)
            con_move_by(cp, MOVE_AUTO_SCROLL, 0, -1);
            break;

        case 0x94:  // CCH (Cancel char)
            con_backspace(cp);
#endif            
        default:
            // Ignore it
            break;
    }
}

static void vt100_csi_tbc(struct vt100* _Nonnull vp, int op)
{
    struct con* cp = vp->emu.cp;

    switch (op) {
        case 0:
            tabs_remove(&cp->tabs, cp->x);
            break;

        case 3:
            tabs_remove_all(&cp->tabs);
            break;

        default:
            // Ignore
            break;
    }
}

static void vt100_csi_c(struct vt100* _Nonnull vp)
{
    struct con* cp = vp->emu.cp;
    const int p = get_nth_csi_parameter(vp, 0, 0);

    switch (p) {
        case 0:
            con_post_report(cp, "\033[?6c");   // VT100
            break;

        default:
            break;
    }
}

static void vt100_csi_h(struct vt100* _Nonnull vp)
{
    struct con* cp = vp->emu.cp;
    const bool is_private_mode = has_private_use_char(vp, '?');

    for (int i = 0; i < vp->parser.num_params; i++) {
        const int p = get_nth_csi_parameter(vp, i, 0);

        if (!is_private_mode) {
            switch (p) {
                case 4: // IRM
                    cp->flags.is_insert_mode = true;
                    break;

                case 20: // LNM
                    cp->flags.is_newline_mode = true;
                    break;

                default:
                    break;
            }
        }
        else {
            switch (p) {
                case 1: // DECCKM
                    cp->flags.is_app_cursor_keys = true;
                    break;

                case 5: // DECSCNM
                    con_set_reverse_screen(cp, true);
                    break;

                case 6: // DECOM
                    con_set_origin_mode(cp, true);
                    break;

                case 7: // DECAWM
                    con_set_auto_wrap(cp, true);
                    break;

                case 8: // DECARM
                    cp->flags.is_auto_repeat = true;
                    break;

                case 25:
                    cp->flags.is_cursor_visible = true;
                    break;

                default:
                    break;
            }
        }
    }
}

static void vt100_csi_l(struct vt100* _Nonnull vp)
{
    struct con* cp = vp->emu.cp;
    const bool is_private_mode = has_private_use_char(vp, '?');

    for (int i = 0; i < vp->parser.num_params; i++) {
        const int p = get_nth_csi_parameter(vp, i, 0);

        if (!is_private_mode) {
            switch (p) {
                case 4: // IRM
                    cp->flags.is_insert_mode = false;
                    break;

                case 20: // LNM
                    cp->flags.is_newline_mode = false;
                    break;

                default:
                    break;
            }
        }
        else {
            switch (p) {
                case 1: // DECCKM
                    cp->flags.is_app_cursor_keys = false;
                    break;

                case 2: // VT52ANM
                    (void)con_set_emu(cp, "vt52");
                    break;

                case 5: // DECSCNM
                    con_set_reverse_screen(cp, false);
                    break;

                case 6: // DECOM
                    con_set_origin_mode(cp, false);
                    break;

                case 7: // DECAWM
                    con_set_auto_wrap(cp, false);
                    break;

                case 8: // DECARM
                    cp->flags.is_auto_repeat = false;
                    break;

                case 25:
                    cp->flags.is_cursor_visible = false;
                    break;

                default:
                    break;
            }
        }
    }
}

static void vt100_csi_m(struct vt100* _Nonnull vp)
{
    struct con* cp = vp->emu.cp;

    // No parameter means 0 (reset)
    if (vp->parser.num_params == 0) {
        con_reset_rendition(cp);
        return;
    }

    for (int i = 0; i < vp->parser.num_params; i++) {
        const int p = get_nth_csi_parameter(vp, i, 0);

        switch (p) {
            case 0:     // Reset Character Attributes
                con_reset_rendition(cp);
                break;

            case 1:     // Bold or increased intensity
                cp->rendition.is_bold = 1;
                break;

            case 2:     // Dimmed
                cp->rendition.is_dimmed = 1;
                break;

            case 3:     // Italic
                cp->rendition.is_italic = 1;
                break;

            case 4:     // Underlined
                cp->rendition.is_underlined = 1;
                break;

            case 5:     // Blink
                cp->rendition.is_blink = 1;
                break;

            case 7:     // Reverse
                cp->rendition.is_reverse = 1;
                break;

            case 8:     // Hidden
                cp->rendition.is_hidden = 1;
                break;

            case 9:     // Strikethrough
                cp->rendition.is_strikethrough = 1;
                break;

            case 22:    // Reset Bold/Dimmed
                cp->rendition.is_bold = 0;
                cp->rendition.is_dimmed = 0;
                break;

            case 23:    // Reset italic
                cp->rendition.is_italic = 0;
                break;

            case 24:    // Reset Underlined
                cp->rendition.is_underlined = 0;
                break;

            case 25:    // Reset Blink
                cp->rendition.is_blink = 0;
                break;

            case 27:    // Reset Reverse
                cp->rendition.is_reverse = 0;
                break;

            case 28:    // Reset Hidden
                cp->rendition.is_hidden = 0;
                break;

            case 29:    // Reset Strikethrough
                cp->rendition.is_strikethrough = 0;
                break;

            case 30:    // Foreground color
            case 31:
            case 32:
            case 33:
            case 34:
            case 35:
            case 36:
            case 37:
                con_set_fg_color(cp, color_make_index(p - 30));
                break;

            case 39:    // Default Foreground color
                con_set_default_fg_color(cp);
                break;

            case 40:    // Background color
            case 41:
            case 42:
            case 43:
            case 44:
            case 45:
            case 46:
            case 47:
                con_set_bg_color(cp, color_make_index(p - 40));
                break;

            case 49:    // Default Background color
                con_set_default_bg_color(cp);
                break;

            default:
                break;
        }
    }
}

static void vt100_csi_n(struct vt100* _Nonnull vp)
{
    struct con* cp = vp->emu.cp;
    const bool is_private_mode = has_private_use_char(vp, '?');

    for (int i = 0; i < vp->parser.num_params; i++) {
        const int p = get_nth_csi_parameter(vp, i, 0);

        if (!is_private_mode) {
            switch (p) {
                case 5: // Request status of terminal
                    con_post_report(cp, "\033[0n");   // OK
                    break;

                case 6: { // Request cursor position
                    char buf[MAX_MESSAGE_LENGTH];
                    const int y = (cp->flags.is_origin_mode) ? cp->y - cp->margin_top : cp->y;

                    siprintf(buf, "\033[%d;%dR", y + 1, cp->x + 1);
                    con_post_report(cp, buf);
                    break;
                }

                default:
                    break;
            }
        }
        else {
            switch (p) {
                case 15: // Request status of printer
                    con_post_report(cp, "\033[?13n");  // None
                    break;

                default:
                    break;
            }
        }
    }
}

static void vt100_csi_y(struct vt100* _Nonnull vp)
{
    // Resets the terminal no matter which test is requested. There's nothing to
    // test and there's no reply.
    if (get_nth_csi_parameter(vp, 0, 0) == 2) {
        vt100_reset(vp);
    }
}

// Serena specific: selects the display mode. See console_priv.h
static void vt100_csi_display_mode(struct vt100* _Nonnull vp)
{
    con_set_display_mode(vp->emu.cp, get_nth_csi_parameter(vp, 0, 0), get_nth_csi_parameter(vp, 1, 0), get_nth_csi_parameter(vp, 2, 0),
        get_nth_csi_parameter(vp, 3, 1) == 2);
}

static void vt100_csi(struct vt100* _Nonnull vp, unsigned char ch)
{
    struct con* cp = vp->emu.cp;
    const int marker = get_csi_private_marker(vp);

    // None of the supported control functions has intermediate characters and
    // only SM, RM and DSR have a private ('?') variant. Ignore everything else,
    // e.g. CSI > c (secondary DA) or CSI ? 6 J
    if (has_intermediate_chars(vp)) {
        return;
    }
    if (marker == '=' && ch == 'z') {
        vt100_csi_display_mode(vp);
        return;
    }
    if (marker != 0 && !(marker == '?' && (ch == 'h' || ch == 'l' || ch == 'n'))) {
        return;
    }

    switch (ch) {
        case 'c':   // DA
            vt100_csi_c(vp);
            break;

        case 'f':   // HVP
            con_move_to_origin(cp, get_nth_csi_parameter(vp, 1, 1) - 1, get_nth_csi_parameter(vp, 0, 1) - 1);
            break;

        case 'g':   // TBC
            vt100_csi_tbc(vp, get_csi_parameter(vp, 0));
            break;

        case 'h':
            vt100_csi_h(vp);
            break;

        case 'l':
            vt100_csi_l(vp);
            break;

        case 'm':   // SGR
            vt100_csi_m(vp);
            break;

        case 'n':   // DSR
            vt100_csi_n(vp);
            break;

        case 'r':   // DECSTBM
            con_set_margins(cp, get_nth_csi_parameter(vp, 0, 1) - 1, get_nth_csi_parameter(vp, 1, cp->bounds.bottom));
            break;

        case 'y':   // DECTST
            vt100_csi_y(vp);
            break;

        case 'A':   // CUU
            con_move_by(cp, MOVE_CLAMP, 0, -get_csi_parameter(vp, 1));
            break;

        case 'B':   // CUD
            con_move_by(cp, MOVE_CLAMP, 0, get_csi_parameter(vp, 1));
            break;

        case 'C':   // CUF
            con_move_by(cp, MOVE_CLAMP, get_csi_parameter(vp, 1), 0);
            break;

        case 'D':   // CUB
            con_move_by(cp, MOVE_CLAMP, -get_csi_parameter(vp, 1), 0);
            break;

        case 'H':   // CUP
            con_move_to_origin(cp, get_nth_csi_parameter(vp, 1, 1) - 1, get_nth_csi_parameter(vp, 0, 1) - 1);
            break;

        case 'K':   // EL
            con_clear_line(cp, cp->y, (clear_line_t) get_csi_parameter(vp, 0));
            break;

        case 'J':   // ED
            con_clear_screen(cp, (clear_screen_t) get_csi_parameter(vp, 0));
            break;

        case 'P':   // DCH
            con_delete_chars(cp, get_csi_parameter(vp, 1));
            break;

        case 'L':   // IL
            con_insert_lines(cp, get_csi_parameter(vp, 1));
            break;

        case 'M':   // DL
            con_delete_lines(cp, get_csi_parameter(vp, 1));
            break;

        default:
            // Ignore
            break;
    }
}

// Designates a character set (SCS): ESC ( F selects G0 and ESC ) F selects G1
static void vt100_esc_scs(struct vt100* _Nonnull vp, int cset, unsigned char ch)
{
    switch (ch) {
        case 'A':   vp->g[cset] = &font_vt100_uk; break;
        case 'B':   vp->g[cset] = &font_vt100_us; break;
        case '0':   vp->g[cset] = &font_vt100_ldcs; break;
        case '1':   vp->g[cset] = &font_vt100_us; break;    // Alternate character ROM: standard characters
        case '2':   vp->g[cset] = &font_vt100_ldcs; break;  // Alternate character ROM: special graphics
        default:    break;
    }

    vp->emu.cp->font = vp->g[vp->gl];
}

static void vt100_esc(struct vt100* _Nonnull vp, unsigned char ch)
{
    struct con* cp = vp->emu.cp;
    const vt500parse_t* p = &vp->parser;

    // Sequences with intermediate characters. Only SCS and DECALN are supported.
    // Ignore everything else, e.g. ESC # 6 (DECDWL)
    if (p->num_intermediate_chars > 0) {
        if (p->num_intermediate_chars == 1) {
            switch (p->intermediate_chars[0]) {
                case '(':   // SCS: G0
                    vt100_esc_scs(vp, CHARSET_G0, ch);
                    break;

                case ')':   // SCS: G1
                    vt100_esc_scs(vp, CHARSET_G1, ch);
                    break;

                case '#':
                    if (ch == '8') {    // DECALN
                        con_fill_rect(cp, cp->bounds, 'E');
                        con_set_margins(cp, cp->bounds.top, cp->bounds.bottom);
                    }
                    break;

                default:
                    // Ignore
                    break;
            }
        }
        return;
    }

    switch (ch) {
        case '7':   // ANSI: DECSC
            con_save_cursor(cp);
            vt100_save_charsets(vp);
            break;

        case '8':   // ANSI: DECRC
            con_restore_cursor(cp);
            vt100_restore_charsets(vp);
            break;

        case '=':   // DEC: DECKPAM
            cp->flags.is_app_keypad = true;
            break;

        case '>':   // DEC: DECKPNM
            cp->flags.is_app_keypad = false;
            break;

        case 'D':   // ANSI: IND
            con_move_by(cp, MOVE_AUTO_SCROLL, 0, 1);
            break;

        case 'M':   // ANSI: RI
            con_move_by(cp, MOVE_AUTO_SCROLL, 0, -1);
            break;

        case 'E':   // ANSI: NEL
            con_move_by(cp, MOVE_AUTO_SCROLL, -cp->x, 1);
            break;

        case 'H':   // ANSI: HTS
            tabs_insert(&cp->tabs, cp->x);
            break;

        case 'N':   // DEC: SS2
        case 'O':   // DEC: SS3
            if (vp->gl_ss23 < 0) {
                vp->gl_ss23 = vp->gl;
                vp->gl = (ch == 'N') ? CHARSET_G2 : CHARSET_G3;
                cp->font = vp->g[vp->gl];
            }
            break;

        case 'Z':   // ANSI: DECID
            con_post_report(cp, "\033[?6c");  // VT100
            break;

        case 'c':   // ANSI: RIS
            vt100_reset(vp);
            break;

        default:
            // Ignore
            break;
    }
}

// Prints the given code point. Code points U+0000 - U+007F go through the active
// character set (GL).
static void vt100_print_char(struct vt100* _Nonnull vp, uint32_t ch)
{
    con_print_char(vp->emu.cp, ch);

    // A single shift (SS2, SS3) applies to the next printed character only
    if (vp->gl_ss23 >= 0) {
        vt100_set_gl(vp, vp->gl_ss23);
    }
}

static void vt100_parse_byte(void* _Nonnull arg, vt500parse_action_t action, unsigned char b)
{
    struct vt100* vp = arg;

    switch (action) {
        case VT500PARSE_ACTION_CSI_DISPATCH:
            vt100_csi(vp, b);
            break;

        case VT500PARSE_ACTION_ESC_DISPATCH:
            vt100_esc(vp, b);
            break;

        case VT500PARSE_ACTION_EXECUTE:
            vt100_execute_c0(vp, b);
            break;

        case VT500PARSE_ACTION_PRINT:
            vt100_print_char(vp, b);
            break;

        default:
            // Ignore
            break;
    }
}


static struct emu* _Nullable vt100_create(struct con* _Nonnull cp)
{
    struct vt100* vp = calloc(1, sizeof(struct vt100));

    if (vp == NULL) {
        return NULL;
    }

    vp->emu.ops = &emu_vt100_ops;
    vp->emu.cp = cp;
    vt500parse_init(&vp->parser, vt100_parse_byte, vp);
    vt100_reset_charsets(vp);

    return &vp->emu;
}

static void vt100_destroy(struct emu* _Nonnull ep)
{
    free(ep);
}

// The designated character sets are still valid after a trip to VT52 mode
static void vt100_activate(struct emu* _Nonnull ep)
{
    struct vt100* vp = (struct vt100*)ep;

    vt500parse_reset(&vp->parser);
    vt100_set_gl(vp, CHARSET_G0);
}

// C0 controls and ASCII characters go through the escape sequence parser. All
// other code points are printed if the parser is in its ground state and are
// ignored inside of an escape sequence. The C1 controls U+0080 - U+009F are not
// supported and ignored. DEL is always ignored.
static void vt100_put_char(struct emu* _Nonnull ep, uint32_t ch)
{
    struct vt100* vp = (struct vt100*)ep;

    if (ch == 0x7f) {
        return;
    }

    if (ch < 0x80) {
        vt500parse_do_state_change(&vp->parser, (unsigned char)ch);
    }
    else if (ch >= 0xa0 && vp->parser.state == VT500PARSE_STATE_GROUND) {
        vt100_print_char(vp, ch);
    }
}

static void vt100_put_text(struct emu* _Nonnull ep, const unsigned char* _Nonnull chars, size_t nchars)
{
    struct vt100* vp = (struct vt100*)ep;

    // A single shift changes the character set after the first character
    if (vp->gl_ss23 >= 0 && nchars > 0) {
        con_print_text(ep->cp, chars, 1);
        vt100_set_gl(vp, vp->gl_ss23);
        chars++;
        nchars--;
    }
    con_print_text(ep->cp, chars, nchars);
}

static bool vt100_is_plain_text(const struct emu* _Nonnull ep)
{
    return ((const struct vt100*)ep)->parser.state == VT500PARSE_STATE_GROUND;
}

static size_t vt100_map_key(const struct emu* _Nonnull ep, char32_t ch, uint32_t flags, char* _Nonnull buf)
{
    // DEC's manual says that this mode only works together with the keypad application
    // mode. xterm and others don't require this and so do we
    const bool is_app_cursor_keys = ep->cp->flags.is_app_cursor_keys;
    char kpch = emu_app_keypad_char(ep, ch, flags);

    if (kpch == 0 && ep->cp->flags.is_app_keypad && (flags & HID_MODIFIER_KEY_PAD)) {
        // The VT52 doesn't have these keys
        switch (ch) {
            case '-':   kpch = 'm'; break;
            case ',':   kpch = 'l'; break;
            default:    break;
        }
    }
    if (kpch) {
        buf[0] = '\033';
        buf[1] = 'O';
        buf[2] = kpch;
        return 3;
    }

    switch (ch) {
        case KEY_CHAR_CURSOR_UP:    return emu_key_seq(buf, (is_app_cursor_keys) ? "\033OA" : "\033[A");
        case KEY_CHAR_CURSOR_DOWN:  return emu_key_seq(buf, (is_app_cursor_keys) ? "\033OB" : "\033[B");
        case KEY_CHAR_CURSOR_RIGHT: return emu_key_seq(buf, (is_app_cursor_keys) ? "\033OC" : "\033[C");
        case KEY_CHAR_CURSOR_LEFT:  return emu_key_seq(buf, (is_app_cursor_keys) ? "\033OD" : "\033[D");
        case KEY_CHAR_INSERT:       return emu_key_seq(buf, "\033[2~");
        case KEY_CHAR_HOME:         return emu_key_seq(buf, "\033[1~");
        case KEY_CHAR_PAGE_UP:      return emu_key_seq(buf, "\033[5~");
        case KEY_CHAR_DELETE:       return emu_key_seq(buf, "\033[3~");
        case KEY_CHAR_END:          return emu_key_seq(buf, "\033[8~");
        case KEY_CHAR_PAGE_DOWN:    return emu_key_seq(buf, "\033[6~");
        case KEY_CHAR_F1:           return emu_key_seq(buf, "\033OP");    // PF1 - PF4
        case KEY_CHAR_F2:           return emu_key_seq(buf, "\033OQ");
        case KEY_CHAR_F3:           return emu_key_seq(buf, "\033OR");
        case KEY_CHAR_F4:           return emu_key_seq(buf, "\033OS");
        case KEY_CHAR_F5:           return emu_key_seq(buf, "\033[15~");
        case KEY_CHAR_F6:           return emu_key_seq(buf, "\033[17~");
        case KEY_CHAR_F7:           return emu_key_seq(buf, "\033[18~");
        case KEY_CHAR_F8:           return emu_key_seq(buf, "\033[19~");
        case KEY_CHAR_F9:           return emu_key_seq(buf, "\033[20~");
        case KEY_CHAR_F10:          return emu_key_seq(buf, "\033[21~");
        case KEY_CHAR_F11:          return emu_key_seq(buf, "\033[23~");
        case KEY_CHAR_F12:          return emu_key_seq(buf, "\033[24~");
        case KEY_CHAR_F13:          return emu_key_seq(buf, "\033[25~");
        case KEY_CHAR_F14:          return emu_key_seq(buf, "\033[26~");
        case KEY_CHAR_F15:          return emu_key_seq(buf, "\033[28~");
        case KEY_CHAR_F16:          return emu_key_seq(buf, "\033[29~");
        case KEY_CHAR_F17:          return emu_key_seq(buf, "\033[31~");
        case KEY_CHAR_F18:          return emu_key_seq(buf, "\033[32~");
        case KEY_CHAR_F19:          return emu_key_seq(buf, "\033[33~");
        case KEY_CHAR_F20:          return emu_key_seq(buf, "\033[34~");
        default:                    return emu_key_char(buf, ch);
    }
}


const struct emu_ops emu_vt100_ops = {
    "vt100",
    vt100_create,
    vt100_destroy,
    vt100_activate,
    vt100_put_char,
    vt100_put_text,
    vt100_is_plain_text,
    vt100_map_key
};
