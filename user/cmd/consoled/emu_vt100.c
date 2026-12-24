// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "console_priv.h"
#include <stdio.h>


static bool has_private_use_char(struct con* _Nonnull cp, char ch)
{
    return cp->vtparser.vt500.num_intermediate_chars > 0 && cp->vtparser.vt500.intermediate_chars[0] == ch;
}

// Returns the private parameter marker ('<', '=', '>' or '?') of the current
// CSI sequence; 0 if there is none. The parser collects the marker as the first
// intermediate character.
static int get_csi_private_marker(struct con* _Nonnull cp)
{
    const vt500parse_t* p = &cp->vtparser.vt500;
    const unsigned char ch = (p->num_intermediate_chars > 0) ? p->intermediate_chars[0] : 0;

    return (ch >= 0x3c && ch <= 0x3f) ? ch : 0;
}

// Returns true if the current sequence has intermediate characters (0x20 -
// 0x2F). The private marker of a CSI sequence doesn't count.
static bool has_intermediate_chars(struct con* _Nonnull cp)
{
    const vt500parse_t* p = &cp->vtparser.vt500;

    for (int i = 0; i < p->num_intermediate_chars; i++) {
        if (p->intermediate_chars[i] >= 0x20 && p->intermediate_chars[i] <= 0x2f) {
            return true;
        }
    }
    return false;
}

static int get_csi_parameter(struct con* _Nonnull cp, int def_value)
{
    const int val = (cp->vtparser.vt500.num_params > 0) ? cp->vtparser.vt500.params[0] : 0;
    return (val > 0) ? val : def_value;
}

static int get_nth_csi_parameter(struct con* _Nonnull cp, int idx, int def_value)
{
    const int val = (cp->vtparser.vt500.num_params > idx) ? cp->vtparser.vt500.params[idx] : 0;
    return (val > 0) ? val : def_value;
}


// Interprets the given byte as a C0/C1 control character and either executes it or ignores it.
// \param cp the console
// \param ch the character
static void vt100_execute_c0(struct con* _Nonnull cp, unsigned char ch)
{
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
            cp->gl = CHARSET_G1;
            break;

        case 0x0f:  // SI (Shift In)
            cp->gl = CHARSET_G0;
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

static void vt100_csi_tbc(struct con* _Nonnull cp, int op)
{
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

static void vt100_csi_c(struct con* _Nonnull cp)
{
    const int p = get_nth_csi_parameter(cp, 0, 0);

    switch (p) {
        case 0:
            con_post_report(cp, "\033[?6c");   // VT100
            break;

        default:
            break;
    }
}

static void vt100_csi_h(struct con* _Nonnull cp)
{
    const bool is_private_mode = has_private_use_char(cp, '?');

    for (int i = 0; i < cp->vtparser.vt500.num_params; i++) {
        const int p = get_nth_csi_parameter(cp, i, 0);

        if (!is_private_mode) {
            switch (p) {
                case 4: // IRM
                    cp->flags.is_insert_mode = true;
                    break;

                default:
                    break;
            }
        }
        else {
            switch (p) {
                case 7: // DECAWM
                    cp->flags.is_auto_wrap = true;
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

static void vt100_csi_l(struct con* _Nonnull cp)
{
    const bool is_private_mode = has_private_use_char(cp, '?');

    for (int i = 0; i < cp->vtparser.vt500.num_params; i++) {
        const int p = get_nth_csi_parameter(cp, i, 0);

        if (!is_private_mode) {
            switch (p) {
                case 4: // IRM
                    cp->flags.is_insert_mode = false;
                    break;

                default:
                    break;
            }
        }
        else {
            switch (p) {
                case 2: // VT52ANM
                    con_set_compat_mode(cp, COMPAT_VT52);
                    break;

                case 7: // DECAWM
                    cp->flags.is_auto_wrap = false;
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

static void vt100_csi_m(struct con* _Nonnull cp)
{
    // No parameter means 0 (reset)
    if (cp->vtparser.vt500.num_params == 0) {
        con_reset_rendition(cp);
        return;
    }

    for (int i = 0; i < cp->vtparser.vt500.num_params; i++) {
        const int p = get_nth_csi_parameter(cp, i, 0);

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

static void vt100_csi_n(struct con* _Nonnull cp)
{
    const bool is_private_mode = has_private_use_char(cp, '?');

    for (int i = 0; i < cp->vtparser.vt500.num_params; i++) {
        const int p = get_nth_csi_parameter(cp, i, 0);

        if (!is_private_mode) {
            switch (p) {
                case 5: // Request status of terminal
                    con_post_report(cp, "\033[0n");   // OK
                    break;

                case 6: { // Request cursor position
                    char buf[MAX_MESSAGE_LENGTH];

                    sprintf(buf, "\033[%d;%dR", cp->y + 1, cp->x + 1);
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

static void vt100_csi_y(struct con* _Nonnull cp)
{
    if (get_nth_csi_parameter(cp, 0, 0) != 2) {
        return;
    }

    switch (get_nth_csi_parameter(cp, 1, 0)) {
        case 1:
        case 2:
        case 4:
        case 9:
        case 10:
        case 12:
        case 16:
        case 24:
            con_post_report(cp, "\033[0n");   // OK
            break;

        default:
            break;
    }
}

static void vt100_csi(struct con* _Nonnull cp, unsigned char ch)
{
    const int marker = get_csi_private_marker(cp);

    // None of the supported control functions has intermediate characters and
    // only SM, RM and DSR have a private ('?') variant. Ignore everything else,
    // e.g. CSI > c (secondary DA) or CSI ? 6 J
    if (has_intermediate_chars(cp)) {
        return;
    }
    if (marker != 0 && !(marker == '?' && (ch == 'h' || ch == 'l' || ch == 'n'))) {
        return;
    }

    switch (ch) {
        case 'c':   // DA
            vt100_csi_c(cp);
            break;

        case 'f':   // HVP
            con_move_to(cp, get_nth_csi_parameter(cp, 1, 1) - 1, get_nth_csi_parameter(cp, 0, 1) - 1);
            break;

        case 'g':   // TBC
            vt100_csi_tbc(cp, get_csi_parameter(cp, 0));
            break;

        case 'h':
            vt100_csi_h(cp);
            break;

        case 'l':
            vt100_csi_l(cp);
            break;

        case 'm':   // SGR
            vt100_csi_m(cp);
            break;

        case 'n':   // DSR
            vt100_csi_n(cp);
            break;

        case 'y':   // DECTST
            vt100_csi_y(cp);
            break;

        case 'A':   // CUU
            con_move_by(cp, MOVE_CLAMP, 0, -get_csi_parameter(cp, 1));
            break;

        case 'B':   // CUD
            con_move_by(cp, MOVE_CLAMP, 0, get_csi_parameter(cp, 1));
            break;

        case 'C':   // CUF
            con_move_by(cp, MOVE_CLAMP, get_csi_parameter(cp, 1), 0);
            break;

        case 'D':   // CUB
            con_move_by(cp, MOVE_CLAMP, -get_csi_parameter(cp, 1), 0);
            break;

        case 'H':   // CUP
            con_move_to(cp, get_nth_csi_parameter(cp, 1, 1) - 1, get_nth_csi_parameter(cp, 0, 1) - 1);
            break;

        case 'K':   // EL
            con_clear_line(cp, cp->y, (clear_line_t) get_csi_parameter(cp, 0));
            break;

        case 'J':   // ED
            con_clear_screen(cp, (clear_screen_t) get_csi_parameter(cp, 0));
            break;

        case 'P':   // DCH
            con_delete_chars(cp, get_csi_parameter(cp, 1));
            break;

        case 'L':   // IL
            con_insert_lines(cp, get_csi_parameter(cp, 1));
            break;

        case 'M':   // DL
            con_delete_lines(cp, get_csi_parameter(cp, 1));
            break;

        default:
            // Ignore
            break;
    }
}

// Designates a character set (SCS): ESC ( F selects G0 and ESC ) F selects G1
static void vt100_esc_scs(struct con* _Nonnull cp, int cset, unsigned char ch)
{
    switch (ch) {
        case 'A':   cp->g[cset] = &font_vt100_uk; break;
        case 'B':   cp->g[cset] = &font_vt100_us; break;
        case '0':   cp->g[cset] = &font_vt100_ldcs; break;
        case '1':   cp->g[cset] = &font_vt100_uk; break;
        case '2':   cp->g[cset] = &font_vt100_us; break;
        default:    break;
    }
}

static void vt100_esc(struct con* _Nonnull cp, unsigned char ch)
{
    const vt500parse_t* p = &cp->vtparser.vt500;

    // Sequences with intermediate characters. Only SCS is supported. Ignore
    // everything else, e.g. ESC # 8 (DECALN)
    if (p->num_intermediate_chars > 0) {
        if (p->num_intermediate_chars == 1) {
            switch (p->intermediate_chars[0]) {
                case '(':   // SCS: G0
                    vt100_esc_scs(cp, CHARSET_G0, ch);
                    break;

                case ')':   // SCS: G1
                    vt100_esc_scs(cp, CHARSET_G1, ch);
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
            break;

        case '8':   // ANSI: DECRC
            con_restore_cursor(cp);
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
            if (cp->gl_ss23 < 0) {
                cp->gl_ss23 = cp->gl;
                cp->gl = (ch == 'N') ? CHARSET_G2 : CHARSET_G3;
            }
            break;

        case 'Z':   // ANSI: DECID
            con_post_report(cp, "\033[?6c");  // VT100
            break;

        case 'c':   // ANSI: RIS
            // Resets the modes, attributes, character sets and tab stops, then
            // clears the screen and homes the cursor
            con_reset(cp);
            con_clear_screen(cp, CLEAR_SCREEN_ALL_AND_SCROLLBACK);
            break;

        default:
            // Ignore
            break;
    }
}

void vt100_parse_byte(struct con* _Nonnull cp, vt500parse_action_t action, unsigned char b)
{
    switch (action) {
        case VT500PARSE_ACTION_CSI_DISPATCH:
            vt100_csi(cp, b);
            break;

        case VT500PARSE_ACTION_ESC_DISPATCH:
            vt100_esc(cp, b);
            break;

        case VT500PARSE_ACTION_EXECUTE:
            vt100_execute_c0(cp, b);
            break;

        case VT500PARSE_ACTION_PRINT:
            con_print_char(cp, b);
            break;

        default:
            // Ignore
            break;
    }
}
