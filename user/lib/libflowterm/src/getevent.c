// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "__flowterm.h"
#include <stdbool.h>
#include <stdlib.h>
#include <ext/math.h>
#include <serena/fd.h>
#include <serena/tty.h>

// Generated in place of an invalid UTF-8 byte sequence
#define UNICODE_REPLACEMENT_CHAR    0xfffd

#define STATE_TEXT          0
#define STATE_ESC           1
#define STATE_BRACKET_CSI   2   // Inside an 'ESC [' escape sequence payload [payload length: N chars]
#define STATE_APP_MODE_CSI  3   // Inside an 'ESC O' escape sequence payload (keypad app mode) [payload length: 1 char]
#define STATE_VT52_KEYPAD   4   // Inside an 'ESC ?' escape sequence payload (VT52 alternate keypad mode) [payload length: 1 char]


void __ft_init_input(struct ft_input* _Nonnull self)
{
    for (int i = 0; i < _FT_EVENT_NODE_COUNT; i++) {
        queue_add_last(&self->evt_cache, &self->evt_nodes[i].node);
    }
}

static ft_event_t* _Nullable _acquire_event(struct ft_input* _Nonnull self)
{
    struct ft_event_node* evt = (struct ft_event_node*)self->evt_cache.first;

    if (evt) {
        _queue_remove_first(&self->evt_cache);
    }
    else {
        // All nodes are queued up with events that nobody has asked for yet.
        // Drop the oldest event to make room. Dropping the new event instead
        // could block a caller forever that waits for exactly this event (e.g.
        // a cursor position report).
        evt = (struct ft_event_node*)queue_remove_first(&self->evt_queue);
        if (evt == NULL) {
            return NULL;
        }
    }

    _queue_add_last(&self->evt_queue, &evt->node);
    return &evt->evt;
}

#define _put_char_event(__self, __evt, __ch) \
__evt = _acquire_event(__self); \
if (__evt) { \
    (__evt)->type = FT_EVT_CHAR; \
    (__evt)->data.character.unicode = __ch; \
}

static bool _parse_csi_params(const char* _Nonnull csi, int paramsCount, unsigned short* _Nonnull params)
{
    char* ep = NULL;

    for (int i = 0; i < paramsCount; i++) {
        params[i] = (unsigned short)strtol(csi, &ep, 10);
        if ((paramsCount > 1) && (i < (paramsCount - 1)) && (*ep != ';')) {
            return false;
        }
        csi = (const char*)(ep + 1);
    }

    return true;
}

// First character in 'csi' is the first character after the CSI prefix: '\e['. 
static ft_event_t* _Nullable _put_esc_bracket_event(struct ft_input* _Nonnull self, const char* _Nonnull csi, short len)
{
#define TILDE_CSI_CODE_TABLE_SIZE   34
    static const unsigned short g_tilde_csi_code_to_pua_code[TILDE_CSI_CODE_TABLE_SIZE] = {
        FT_CHAR_HOME,
        FT_CHAR_INSERT,
        FT_CHAR_DELETE,
        0,
        FT_CHAR_PAGE_UP,
        FT_CHAR_PAGE_DOWN,
        0,
        FT_CHAR_END,
        0,
        0,
        FT_CHAR_FKEY_F1,
        FT_CHAR_FKEY_F2,
        FT_CHAR_FKEY_F3,
        FT_CHAR_FKEY_F4,
        FT_CHAR_FKEY_F5,
        0,
        FT_CHAR_FKEY_F6,
        FT_CHAR_FKEY_F7,
        FT_CHAR_FKEY_F8,
        FT_CHAR_FKEY_F9,
        FT_CHAR_FKEY_F10,
        0,
        FT_CHAR_FKEY_F11,
        FT_CHAR_FKEY_F12,
        FT_CHAR_FKEY_F13,
        FT_CHAR_FKEY_F14,
        0,
        FT_CHAR_FKEY_F15,
        FT_CHAR_FKEY_F16,
        0,
        FT_CHAR_FKEY_F17,
        FT_CHAR_FKEY_F18,
        FT_CHAR_FKEY_F19,
        FT_CHAR_FKEY_F20,
    };
    unsigned short p[4];
    bool doGenericReport = false;

    if (len == 0) {
        return NULL;
    }

    ft_event_t* evt = _acquire_event(self);
    if (evt == NULL) {
        return NULL;
    }
    evt->type = FT_EVT_INVALID_REPORT;

    switch (csi[0]) {
        case 'A':   // "\e[A"
            evt->type = FT_EVT_CHAR;
            evt->data.character.unicode = FT_CHAR_CURSOR_UP;
            break;

        case 'B':   // "\e[B"
            evt->type = FT_EVT_CHAR;
            evt->data.character.unicode = FT_CHAR_CURSOR_DOWN;
            break;

        case 'D':   // "\e[D"
            evt->type = FT_EVT_CHAR;
            evt->data.character.unicode = FT_CHAR_CURSOR_LEFT;
            break;

        case 'C':   // "\e[C"
            evt->type = FT_EVT_CHAR;
            evt->data.character.unicode = FT_CHAR_CURSOR_RIGHT;
            break;

        case 'M':   // "\e [ M Cb Cx Cy"        Legacy Mouse Event
            if (len == 4) {
                evt->type = FT_EVT_MOUSE_DOWN;
                evt->data.mouse.modifiers = 0;
                evt->data.mouse.button_number = csi[1] - 32;
                evt->data.mouse.x = csi[2] - 32;
                evt->data.mouse.y = csi[3] - 32;
            }
            break;

        case '<':   // "\e [ < Cb ; Cx ; Cy (M|m)"  SGR Mouse Event
            if (_parse_csi_params(csi + 1, 3, p)) {
                const bool isButtonPressed = (csi[len - 1] == 'M');
                const bool hasMotion = (p[0] & 32);

                if (hasMotion) {
                    evt->type = (isButtonPressed) ? FT_EVT_MOUSE_DRAG : FT_EVT_MOUSE_MOVE;
                } else {
                    evt->type = (isButtonPressed) ? FT_EVT_MOUSE_DOWN : FT_EVT_MOUSE_UP;
                }
                // Bit 5 (32) is the motion flag
                evt->data.mouse.modifiers = p[0] & FT_MODIFIER_MASK;
                evt->data.mouse.button_number = p[0] & ~(FT_MODIFIER_MASK | 32);
                evt->data.mouse.x = p[1];
                evt->data.mouse.y = p[2];
            }
            break;

        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            switch (csi[len - 1]) {
                case '~':   // "\e[ INTEGER ~"
                    if (_parse_csi_params(csi, 1, p)
                        && (p[0] > 0 && p[0] <= TILDE_CSI_CODE_TABLE_SIZE)
                        && g_tilde_csi_code_to_pua_code[p[0] - 1] != 0) {
                        evt->type = FT_EVT_CHAR;
                        evt->data.character.unicode = g_tilde_csi_code_to_pua_code[p[0] - 1];
                    }
                    else {
                        // Unknown key
                        doGenericReport = true;
                    }
                    break;

                case 'R':   // "\e[row ; col R"     Cursor Position
                    evt->type = _FT_EVT_CURSOR_POSITION;
                    _parse_csi_params(csi, 2, &evt->data.report.param[0]);
                    break;

                case 'n':   // "\e[0n", "\e[3n"
                    evt->type = _FT_EVT_STATUS;
                    _parse_csi_params(csi, 1, &evt->data.report.param[0]);
                    break;

                default:
                    doGenericReport = true;
                    break;
            }
            break;

        default:
            doGenericReport = true;
            break;
    }


    if (doGenericReport) {
        evt->type = FT_EVT_REPORT;
        _parse_csi_params(csi, FT_MAX_REPORT_PARAMS, &evt->data.report.param[0]);
        evt->data.report.first_char = csi[0];
        evt->data.report.last_char = csi[len - 1];
    }

    return evt;
}

// Character 'ch' is the first (and last) character after the 'ESC O' CSI.
static ft_event_t* _Nullable _put_app_mode_event(struct ft_input* _Nonnull self, char ch)
{
    unsigned int uch;
    ft_event_t* evt = _acquire_event(self);
    
    if (evt == NULL) {
        return NULL;
    }

    switch (ch) {
        // Cursor keys in application mode
        case 'A':   uch = FT_CHAR_CURSOR_UP; break;
        case 'B':   uch = FT_CHAR_CURSOR_DOWN; break;
        case 'C':   uch = FT_CHAR_CURSOR_RIGHT; break;
        case 'D':   uch = FT_CHAR_CURSOR_LEFT; break;

        // PF1 - PF4
        case 'P':   uch = FT_CHAR_FKEY_F1; break;
        case 'Q':   uch = FT_CHAR_FKEY_F2; break;
        case 'R':   uch = FT_CHAR_FKEY_F3; break;
        case 'S':   uch = FT_CHAR_FKEY_F4; break;

        case 'w':   uch = FT_CHAR_KEYPAD_7; break;
        case 'x':   uch = FT_CHAR_KEYPAD_8; break;
        case 'y':   uch = FT_CHAR_KEYPAD_9; break;
        case 'm':   uch = FT_CHAR_KEYPAD_MINUS; break;
        case 't':   uch = FT_CHAR_KEYPAD_4; break;
        case 'u':   uch = FT_CHAR_KEYPAD_5; break;
        case 'v':   uch = FT_CHAR_KEYPAD_6; break;
        case 'l':   uch = FT_CHAR_KEYPAD_COMMA; break;
        case 'q':   uch = FT_CHAR_KEYPAD_1; break;
        case 'r':   uch = FT_CHAR_KEYPAD_2; break;
        case 's':   uch = FT_CHAR_KEYPAD_3; break;
        case 'M':   uch = FT_CHAR_KEYPAD_ENTER; break;
        case 'p':   uch = FT_CHAR_KEYPAD_0; break;
        case 'n':   uch = FT_CHAR_KEYPAD_PERIOD; break;
        case 'j':   uch = FT_CHAR_KEYPAD_MUL; break;
        case 'k':   uch = FT_CHAR_KEYPAD_DIV; break;
        default:    uch = 0; break;
    }

    if (uch > 0) {
        evt->type = FT_EVT_CHAR;
        evt->data.character.unicode = uch;
    }
    else {
        evt->type = FT_EVT_INVALID_REPORT;
        evt->data.report.first_char = ch;
        evt->data.report.last_char = ch;
    }

    return evt;
}


#define _append_csi_char(__ch) \
if (self->csi_buffer_index < _FT_CSI_BUFFER_CAPACITY) { \
    self->csi_buffer[self->csi_buffer_index++] = __ch; \
} else { \
    self->csi_overflowed = true; \
}


// Returns the function key that a VT05 represents with the control character 'ch';
// 'ch' if it is not a function key. Note that cursor left and backspace are the same
// character on a VT05.
static unsigned int _map_vt05_char(unsigned char ch)
{
    switch (ch) {
        case 0x0b:  return FT_CHAR_CURSOR_DOWN;
        case 0x18:  return FT_CHAR_CURSOR_RIGHT;
        case 0x1a:  return FT_CHAR_CURSOR_UP;
        case 0x1d:  return FT_CHAR_HOME;
        default:    return ch;
    }
}

// Returns the function key for the VT52 sequence 'ESC ch'; 0 if there is none.
static unsigned int _map_vt52_esc(int ch)
{
    switch (ch) {
        case 'A':   return FT_CHAR_CURSOR_UP;
        case 'B':   return FT_CHAR_CURSOR_DOWN;
        case 'C':   return FT_CHAR_CURSOR_RIGHT;
        case 'D':   return FT_CHAR_CURSOR_LEFT;
        case 'P':   return FT_CHAR_FKEY_F1;
        case 'Q':   return FT_CHAR_FKEY_F2;
        case 'R':   return FT_CHAR_FKEY_F3;
        default:    return 0;
    }
}

static int _read_lookahead_byte(int fd)
{
    //XXX should really use a small timeout instead so that lookahead can
    // work correctly with serial terminals. We're currently assuming that
    // we're always talking to the local console which inserts a CSI atomically.
    // Timeout e.g. 20ms to 100ms or so.  
    char ch;
    const fd_flags_t oflags = fd_setflags(fd, FD_FOP_ADD, O_NONBLOCK);
    const ssize_t nBytesRead = fd_read(fd, &ch, 1);

    fd_setflags(fd, FD_FOP_REPLACE, oflags);
    errno = 0;

    // No byte available (-1, EAGAIN) or EOF (0)
    if (nBytesRead <= 0) {
        return EOF;
    }
    else {
        return (unsigned char)ch;
    }
}

// Feeds 'by' to the UTF-8 decoder. Enqueues a character event and returns it in
// 'pOutEvent' if this completes a character or if the input is invalid. Leaves
// 'pOutEvent' alone if more bytes are needed. Returns false if 'by' has broken off an
// incomplete character. The caller has to process 'by' again in this case because it
// is the start of something new (e.g. an ESC).
static bool _put_text_byte(struct ft_input* _Nonnull self, char by, ft_event_t* _Nullable * _Nonnull pOutEvent)
{
    const bool was_pending = !__utf8_state_isinitial(&self->utf8);
    uint32_t ch;
    ft_event_t* evt;
    const int r = __utf8_decode(&self->utf8, &by, 1, &ch);

    if (r == __UTF8_INCOMPLETE) {
        return true;
    }

    // Text must not be able to pose as a function key
    if (r == __UTF8_INVALID || (ch >= FT_CHAR_FUNCTION_FIRST && ch <= FT_CHAR_FUNCTION_LAST)) {
        ch = UNICODE_REPLACEMENT_CHAR;
    }

    _put_char_event(self, evt, ch);
    *pOutEvent = evt;

    return (r == __UTF8_INVALID && was_pending) ? false : true;
}

// Waits until enough bytes have arrived to generate at least one new event and
// enqueue it in the event queue. Does not block the caller if the termin
// descriptor is configured as NONBLOCKING.
// Reads the input byte by byte so that we never take more bytes from the terminal
// than what the event needs. The remaining input may be meant for another process.
// E.g. the user has already typed the input for the command that the shell is about
// to start.
// Returns -1 on error (including EAGAIN in case of non-blocking), 0 on EOF and
// 1 on event has arrived.
static int _wait_event(struct ft_input* _Nonnull self, int fd, int type)
{
    for (;;) {
        ft_event_t* evt = NULL;
        char by = 0;

        // STATE_ESC does its own reading because it must not block
        if (self->state != STATE_ESC) {
            const ssize_t r = fd_read(fd, &by, 1);

            if (r <= 0) {
                return (int)r;
            }
        }


        switch (self->state) {
            case STATE_TEXT: {
                // Continue an incomplete character. We fall through to the code below
                // if 'by' isn't part of it. 'evt' is the U+FFFD event in this case
                if (!__utf8_state_isinitial(&self->utf8) && _put_text_byte(self, by, &evt)) {
                    break;
                }

                if (type == _FT_TERM_VT05 && (unsigned char)by < 0x80) {
                    // A VT05 doesn't send escape sequences
                    _put_char_event(self, evt, _map_vt05_char((unsigned char)by));
                }
                else if (by == '\033') {
                    self->state = STATE_ESC;
                }
                else {
                    (void)_put_text_byte(self, by, &evt);
                }
                break;
            }

            case STATE_ESC: {
                const int ch = _read_lookahead_byte(fd);

                if (type == _FT_TERM_VT52) {
                    const unsigned int uch = _map_vt52_esc(ch);

                    if (ch == '?') {
                        self->state = STATE_VT52_KEYPAD;
                    }
                    else if (uch) {
                        _put_char_event(self, evt, uch);
                        self->state = STATE_TEXT;
                    }
                    else {
                        // not a function key
                        (void)_put_text_byte(self, (ch == EOF) ? '\033' : (char)ch, &evt);
                        self->state = STATE_TEXT;
                    }
                }
                else if (ch == '[') {
                    self->state = STATE_BRACKET_CSI;
                }
                else if (ch == 'O') {
                    self->state = STATE_APP_MODE_CSI;
                }
                else {
                    // not a CSI
                    (void)_put_text_byte(self, (ch == EOF) ? '\033' : (char)ch, &evt);
                    self->state = STATE_TEXT;
                }
                break;
            }

            case STATE_BRACKET_CSI: {
                // payload length: N characters
                _append_csi_char(by);

                if (by >= '@' && by <= '~') {
                    self->csi_buffer[self->csi_buffer_index] = '\0';
                    if (!self->csi_overflowed) {
                        evt = _put_esc_bracket_event(self, self->csi_buffer, self->csi_buffer_index);
                    }
                    self->csi_buffer_index = 0;
                    self->csi_overflowed = false;

                    self->state = STATE_TEXT;
                }
                break;
            }

            case STATE_VT52_KEYPAD:
            case STATE_APP_MODE_CSI: {
                // payload length: 1 character
                evt = _put_app_mode_event(self, by);
                self->state = STATE_TEXT;
                break;
            }
        }


        if (evt) {
            break;
        }
    }

    return 1;
}


int ft_ctx_getevent(ft_ctx_t _Nonnull self, unsigned int mask, unsigned int flags, ft_event_t* _Nonnull pOutEvent)
{
    struct ft_input* input = self->input;

    if (input == NULL) {
        pOutEvent->type = FT_EVT_EOF;
        return 0;
    }

    __ft_config_termin(self, flags);

    for (;;) {
        struct ft_event_node* the_evt = NULL;
        struct ft_event_node* prev_evt = NULL;

        queue_for_each(&input->evt_queue, struct ft_event_node, it,
            if (((1u << (unsigned int)it->evt.type) & mask) != 0) {
                the_evt = it;
                break;
            }

            prev_evt = it;
        );


        if (the_evt) {
            *pOutEvent = the_evt->evt;
            
            if ((flags & FT_PEEK) == 0) {
                queue_remove(&input->evt_queue, (prev_evt) ? &prev_evt->node : NULL, &the_evt->node);
                _queue_add_first(&input->evt_cache, &the_evt->node);
            }
            return 0;
        }

        const int r = _wait_event(input, self->in_fd, self->type);
        if (r < 0) {
            return -1;
        }
        else if (r == 0) {
            pOutEvent->type = FT_EVT_EOF;
            return 0;
        }
    }
}

void ft_ctx_discard(ft_ctx_t _Nonnull self)
{
    struct ft_input* input = self->input;

    if (input == NULL) {
        return;
    }

    while (!queue_empty(&input->evt_queue)) {
        queue_node_t* evt = queue_remove_first(&input->evt_queue);
        _queue_add_first(&input->evt_cache, evt);
    }

    // Forget the escape sequence or character that we've only received in part so far
    input->state = STATE_TEXT;
    __utf8_state_init(&input->utf8);
    input->csi_buffer_index = 0;
    input->csi_overflowed = false;

    // Fails if the input isn't connected to a terminal. That's fine
    const int saved_err = errno;

    (void)tty_discard(self->in_fd, TTY_DISCARD_INPUT);
    errno = saved_err;
}
