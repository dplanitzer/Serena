// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "console_priv.h"
#include "keymap.h"
#include <stdlib.h>


// The VT05 has no escape sequences. All functions are C0 control characters. The
// only one with parameters is CAD (direct cursor addressing), which is followed
// by a line and a column character.
//
// Differences to the real terminal:
// - uses the full size of the screen instead of 72 x 20 characters
// - LF moves the cursor to the first column, like in all of our emulators
// - no end-of-line tone
// - non-ASCII characters are printed
typedef enum vt05_state {
    VT05_STATE_GROUND = 0,
    VT05_STATE_CAD_Y,       // CAD received; next is the line
    VT05_STATE_CAD_X        // CAD and line received; next is the column
} vt05_state_t;

struct vt05 {
    struct emu      emu;
    vt05_state_t    state;
};


static void vt05_execute_c0(struct vt05* _Nonnull vp, unsigned char ch)
{
    struct con* cp = vp->emu.cp;

    switch (ch) {
        case 0x07:  // BEL (Bell)
            con_bell(cp);
            break;

        case 0x08:  // Cursor left
            con_backspace(cp);
            break;

        case 0x09:  // TAB
            con_tab_fixed(cp);
            break;

        case 0x0a:  // LF (Line Feed)
            con_linefeed(cp);
            break;

        case 0x0b:  // Cursor down
            con_move_by(cp, MOVE_CLAMP, 0, 1);
            break;

        case 0x0d:  // CR (Carriage Return)
            con_move_to(cp, 0, cp->y);
            break;

        case 0x0e:  // CAD (Direct cursor addressing)
            vp->state = VT05_STATE_CAD_Y;
            break;

        case 0x18:  // Cursor right
            con_move_by(cp, MOVE_CLAMP, 1, 0);
            break;

        case 0x1a:  // Cursor up
            con_move_by(cp, MOVE_CLAMP, 0, -1);
            break;

        case 0x1d:  // HOME
            con_move_to(cp, 0, 0);
            break;

        case 0x1e:  // EOL (Erase to end of line)
            con_clear_line(cp, cp->y, CLEAR_LINE_TO_END);
            break;

        case 0x1f:  // EOS (Erase to end of screen)
            con_clear_screen(cp, CLEAR_SCREEN_TO_END);
            break;

        default:    // Ignore. This includes ALT (0x1b)
            break;
    }
}

// Processes the line or column character of a CAD function. A character that is
// out of range is ignored, but it still counts as the line or column.
static void vt05_cad(struct vt05* _Nonnull vp, uint32_t ch)
{
    struct con* cp = vp->emu.cp;

    // Applications may send NULs as filler characters
    if (ch == 0) {
        return;
    }

    if (vp->state == VT05_STATE_CAD_Y) {
        if (ch >= 040 && ch - 040 < cp->bounds.bottom) {
            con_move_to(cp, cp->x, ch - 040);
        }
        vp->state = VT05_STATE_CAD_X;
    }
    else {
        if (ch >= 040 && ch - 040 < cp->bounds.right) {
            con_move_to(cp, ch - 040, cp->y);
        }
        vp->state = VT05_STATE_GROUND;
    }
}


static struct emu* _Nullable vt05_create(struct con* _Nonnull cp)
{
    struct vt05* vp = calloc(1, sizeof(struct vt05));

    if (vp == NULL) {
        return NULL;
    }

    vp->emu.ops = &emu_vt05_ops;
    vp->emu.cp = cp;
    vp->state = VT05_STATE_GROUND;

    return &vp->emu;
}

static void vt05_destroy(struct emu* _Nonnull ep)
{
    free(ep);
}

static void vt05_activate(struct emu* _Nonnull ep)
{
    struct vt05* vp = (struct vt05*)ep;
    struct con* cp = ep->cp;

    vp->state = VT05_STATE_GROUND;

    cp->font = &font_vt100_us;
    cp->flags.is_insert_mode = false;
    con_set_auto_wrap(cp, false);
}

// The C1 controls U+0080 - U+009F and DEL are ignored.
static void vt05_put_char(struct emu* _Nonnull ep, uint32_t ch)
{
    struct vt05* vp = (struct vt05*)ep;

    if (vp->state != VT05_STATE_GROUND) {
        vt05_cad(vp, ch);
    }
    else if (ch < 0x20) {
        vt05_execute_c0(vp, (unsigned char)ch);
    }
    else if (ch < 0x7f) {
        // The VT05 has no lower case characters. It shows 0x60 - 0x7E as
        // 0x40 - 0x5E
        con_print_char(ep->cp, (ch >= 0x60) ? ch - 0x20 : ch);
    }
    else if (ch >= 0xa0) {
        con_print_char(ep->cp, ch);
    }
}

static void vt05_put_text(struct emu* _Nonnull ep, const unsigned char* _Nonnull chars, size_t nchars)
{
    while (nchars-- > 0) {
        vt05_put_char(ep, *chars++);
    }
}

static bool vt05_is_plain_text(const struct emu* _Nonnull ep)
{
    return ((const struct vt05*)ep)->state == VT05_STATE_GROUND;
}

// The VT05 has cursor keys and a home key. Cursor left and backspace generate the
// same code.
static size_t vt05_map_key(const struct emu* _Nonnull ep, char32_t ch, uint32_t flags, char* _Nonnull buf)
{
    switch (ch) {
        case KEY_CHAR_CURSOR_UP:    return emu_key_seq(buf, "\032");
        case KEY_CHAR_CURSOR_DOWN:  return emu_key_seq(buf, "\013");
        case KEY_CHAR_CURSOR_RIGHT: return emu_key_seq(buf, "\030");
        case KEY_CHAR_CURSOR_LEFT:  return emu_key_seq(buf, "\010");
        case KEY_CHAR_HOME:         return emu_key_seq(buf, "\035");
        default:                    return emu_key_char(buf, ch);
    }
}


const struct emu_ops emu_vt05_ops = {
    "vt05",
    vt05_create,
    vt05_destroy,
    vt05_activate,
    vt05_put_char,
    vt05_put_text,
    vt05_is_plain_text,
    vt05_map_key
};
