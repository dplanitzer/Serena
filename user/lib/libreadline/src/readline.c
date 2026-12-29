// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__readline.h"
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ext/__utf8.h>
#include <ext/math.h>

// Shown in place of an invalid UTF-8 byte sequence
#define UNICODE_REPLACEMENT_CHAR    0xfffd


static void rl_delete_history(rl_t _Nonnull self);
static void rl_set_max_history_count(rl_t _Nonnull self, size_t capacity);
static void rl_save_line_if_dirty(rl_t _Nonnull self);
static void rl_set_line(rl_t _Nonnull self, const char* _Nonnull pNewLine);
static void rl_print_input_line(rl_t _Nonnull self);


rl_t _Nullable rl_create(const rl_create_info_t* _Nonnull info)
{
    if (info->tag != RL_CREATE_STRUCT_TAG) {
        return NULL;
    }

    rl_t self = calloc(1, sizeof(struct readline));

    if (self) {
        self->term = (info->term) ? info->term : FT_DEFAULT_CTX;

        self->lrX = info->x;
        self->lrWidth = info->width;

        self->savedLine = NULL;
        self->isDirty = false;

        self->flags.isInsertMode = 1;
        self->flags.isEofAlways = ((info->flags & RL_FLAG_EOF_ALWAYS) == RL_FLAG_EOF_ALWAYS) ? 1 : 0;
        self->flags.isLayoutValid = 0;
    

        if (info->max_history_count > 0) {
            rl_set_max_history_count(self, info->max_history_count);
        }
        if (info->prompt && info->prompt[0] != '\0') {
            rl_set_prompt(self, info->prompt);
        }
    }

    return self;
}

void rl_destroy(rl_t _Nullable self)
{
    if (self) {
        rl_delete_history(self);
        
        free(self->prompt);
        self->prompt = NULL;
        free(self->line);
        self->line = NULL;
        free(self->text);
        self->text = NULL;
        free(self->savedLine);
        self->savedLine = NULL;

        free(self);
    }
}

////////////////////////////////////////////////////////////////////////////////

void rl_set_prompt(rl_t _Nonnull self, const char* _Nonnull str)
{
    char* np = strdup(str);

    if (np) {
        free(self->prompt);
        self->prompt = np;
        self->promptLength = strlen(str);
        self->flags.isLayoutValid = 0;
    }
}

void rl_notify(rl_t _Nonnull self, int flags)
{
    if ((flags & RL_NOTIFY_SCREEN_CHANGED) == RL_NOTIFY_SCREEN_CHANGED) {
        self->flags.isLayoutValid = 0;
    }
}


////////////////////////////////////////////////////////////////////////////////

// Deletes all entries in the history
static void rl_delete_history(rl_t _Nonnull self)
{
    if (self->history) {
        for (size_t i = 0; i < self->historyCount; i++) {
            free(self->history[i]);
            self->history[i] = NULL;
        }

        free(self->history);
        self->history = NULL;
        self->historyCapacity = 0;
        self->historyCount = 0;
        self->historyIndex = 0;
    }
}

// Sets the history capacity. This is the maximum number of entries the history
// will keep. Note that changing the history capacity deletes whatever is
// currently stored in the history. The history capacity is 0 by default.
static void rl_set_max_history_count(rl_t _Nonnull self, size_t capacity)
{
    rl_delete_history(self);

    self->history = calloc(capacity, sizeof(char*));
    self->historyCapacity = (self->history) ? capacity : 0;
    self->historyCount = 0;
    self->historyIndex = 0;
}

// Returns the number of entries that currently exist in the history.
size_t rl_history_count(rl_t _Nonnull self)
{
    return self->historyCount;
}

// Returns a reference to the history entry at the given index. Entries are
// ordered ascending from oldest to newest. Returns NULL if 'idx' is out of range.
const char* _Nullable rl_history_at(rl_t _Nonnull self, size_t idx)
{
    if (idx < self->historyCount) {
        return self->history[idx];
    }
    else {
        errno = EINVAL;
        return NULL;
    }
}

#if 0
static void rl_print_history(rl_t _Nonnull self, const char* _Nonnull info)
{
    printf("\nafter %s:\n", info);
    if (self->historyCount > 0) {
        for (int i = self->historyCount - 1; i >= 0; i--) {
            printf("%d:  \"%s\"\n", i, self->history[i]);
        }
    } else {
        printf("  <empty>\n");
    }
    printf("sel idx: %d\n", self->historyIndex);
}
#endif

// Removes all entries in the history that exactly match 'pLine'. Returns true
// if at least one entry was removed from the stack and false otherwise.
static bool rl_remove_history(rl_t _Nonnull self, char* _Nonnull pLine)
{
    size_t nRemoved = 0;

    for (size_t i = 0; i < self->historyCount; i++) {
        if (!strcmp(pLine, self->history[i])) {
            free(self->history[i]);
            // 0 1 2 3 4 5 6 7
            for (size_t j = i + 1; j < self->historyCount; j++) {
                self->history[j - 1] = self->history[j];
            }
            self->history[self->historyCount - 1] = NULL;
            self->historyCount--;

            if (i <= self->historyIndex) {
                self->historyIndex--;
            }

            nRemoved++;
        }
    }

    return (nRemoved > 0) ? true : false;
}

static void rl_push_history(rl_t _Nonnull self, char* _Nonnull pLine)
{
    if (self->historyCapacity == 0) {
        return;
    }


    // Only add 'pLine' if it isn't empty or purely whitespace
    bool isUseful = false;
    for (size_t i = 0; pLine[i] != '\0'; i++) {
        if (!isspace((unsigned char)pLine[i])) {
            isUseful = true;
            break;
        }
    }
    if (!isUseful) {
        return;
    }

    
    // Remove all existing occurrences 'pLine' from the history. Note that we'll
    // reset the historyIndex to the top of the stack if it turns out that we
    // effectively pulled the entry to which historyIndex pointed, to the top
    // of the history stack.
    const bool didPullUp = rl_remove_history(self, pLine);


    // Add 'pLine' to the history. It replaces the oldest entry if the history
    // is at capacity.
    if (self->historyCount == self->historyCapacity) {
        free(self->history[0]);

        for (size_t i = 1; i < self->historyCount; i++) {
            self->history[i - 1] = self->history[i];
        }

        self->historyCount--;
    }

    self->history[self->historyCount] = strdup(pLine);
    if (self->history[self->historyCount]) {
        self->historyCount++;
    }

    if (didPullUp) {
        self->historyIndex = self->historyCount - 1;
    }
}

static void rl_history_up(rl_t _Nonnull self)
{
    if (self->historyCount == 0 || self->historyIndex < 1) {
        return;
    }

    rl_save_line_if_dirty(self);

    self->historyIndex--;
    rl_set_line(self, self->history[self->historyIndex]);
}

static void rl_history_down(rl_t _Nonnull self)
{
    if (self->historyCount == 0 || self->historyIndex == self->historyCount) {
        return;
    }

    self->historyIndex++;
    if (self->historyIndex < self->historyCount) {
        rl_set_line(self, self->history[self->historyIndex]);
    } else {
        // 'savedLine' is NULL if the line was empty and unchanged when the user
        // moved up into the history
        rl_set_line(self, (self->savedLine) ? self->savedLine : "");
        free(self->savedLine);
        self->savedLine = NULL;
    }
}


////////////////////////////////////////////////////////////////////////////////

// Converts 'count' characters starting at column 'col' to a UTF-8 string and stores it
// in the 'text' buffer. Returns the length of the string in bytes.
static size_t rl_convert_text(rl_t _Nonnull self, int col, int count)
{
    char* p = self->text;

    for (int i = col; i < col + count; i++) {
        const int r = __utf8_encode(self->line[i], p);

        if (r > 0) {
            p += r;
        }
    }
    *p = '\0';

    return p - self->text;
}

// Prints 'count' characters starting at column 'col' at the current cursor position.
static void rl_print_text(rl_t _Nonnull self, int col, int count)
{
    const size_t len = rl_convert_text(self, col, count);

    fwrite(self->text, 1, len, ft_ctx_out(self->term));
}

// Fills the first 'count' columns of the input line with spaces.
static void rl_clear_line(rl_t _Nonnull self, int count)
{
    for (int i = 0; i < count; i++) {
        self->line[i] = ' ';
    }
}

static void rl_save_line_if_dirty(rl_t _Nonnull self)
{
    if (self->isDirty) {
        free(self->savedLine);
        // The line buffer is padded with spaces: save just the text
        rl_convert_text(self, 0, self->textLastCol + 1);
        self->savedLine = strdup(self->text);
        self->isDirty = false;
    }
}

// Replaces the content of the input line with the given string and moves the
// text cursor after the last character in the line. Note that this function
// does not mark the line reader input as dirty.
static void rl_set_line(rl_t _Nonnull self, const char* _Nonnull new_line)
{
    __utf8_state_t st;
    int i = 0;

    rl_clear_line(self, self->textLastCol + 1);

    // 'new_line' is always valid UTF-8 because we've created it ourselves
    __utf8_state_init(&st);
    while (i <= self->lineLastCol && *new_line != '\0') {
        uint32_t ch;
        const int r = __utf8_decode(&st, new_line, 1, &ch);

        if (r != __UTF8_INCOMPLETE) {
            self->line[i++] = (r > 0) ? ch : UNICODE_REPLACEMENT_CHAR;
        }
        new_line++;
    }
    self->textLastCol = i - 1;
    self->cursorX = __min(self->textLastCol + 1, self->lineLastCol);


    ft_ctx_movetox(self->term, self->inputAreaFirstCol + 1);
    rl_print_text(self, 0, self->lineLastCol + 1);
    ft_ctx_movetox(self->term, self->inputAreaFirstCol + self->cursorX + 1);
}

static void rl_print_prompt(rl_t _Nonnull self)
{
    if (self->promptWidth > 0) {
        ft_ctx_movetox(self->term, self->promptX + 1);
        fwrite(self->prompt, 1, self->promptLength, ft_ctx_out(self->term));
    }
}

static void rl_print_input_line(rl_t _Nonnull self)
{
    if (self->textLastCol >= 0) {
        ft_ctx_movetox(self->term, self->inputAreaFirstCol + 1);
        rl_print_text(self, 0, self->textLastCol + 1);
    }
}


////////////////////////////////////////////////////////////////////////////////

static void rl_on_user_input(rl_t _Nonnull self)
{
    self->isDirty = true;
    self->historyIndex = self->historyCount;
}

static void rl_cursor_bol(rl_t _Nonnull self)
{
    self->cursorX = 0;
    ft_ctx_movetox(self->term, self->inputAreaFirstCol + 1);
}

static void rl_cursor_eol(rl_t _Nonnull self)
{
    self->cursorX = __min(self->textLastCol + 1, self->lineLastCol);
    ft_ctx_movetox(self->term, self->inputAreaFirstCol + self->cursorX + 1);
}

static void rl_cursor_left(rl_t _Nonnull self)
{
    if (self->cursorX > 0) {
        self->cursorX--;
        ft_ctx_move(self->term, -1, 0);
    }
}

static void rl_cursor_right(rl_t _Nonnull self)
{
    if (self->cursorX <= self->textLastCol && self->cursorX < self->lineLastCol) {
        self->cursorX++;
        ft_ctx_move(self->term, 1, 0);
    }
}

static void rl_cls(rl_t _Nonnull self)
{
    // Clear the screen but preserve the current state of the input line. This
    // action does not count as dirtying the input buffer.
    ft_ctx_cls(self->term);
    rl_print_prompt(self);
    rl_print_input_line(self);
    ft_ctx_movetox(self->term, self->inputAreaFirstCol + self->cursorX + 1);
}

static void rl_input_bs(rl_t _Nonnull self)
{
    if (self->cursorX == 0 || self->textLastCol < 0) {
        return;
    }


    for (int i = self->cursorX; i <= self->textLastCol; i++) {
        self->line[i - 1] = self->line[i];
    }
    self->line[self->textLastCol] = ' ';

    self->cursorX--;
    self->textLastCol--;

    fputc(8, ft_ctx_out(self->term));
    rl_print_text(self, self->cursorX, (self->textLastCol + 2) - self->cursorX);
    ft_ctx_movetox(self->term, self->inputAreaFirstCol + self->cursorX + 1);

    rl_on_user_input(self);
}

static void rl_input_del(rl_t _Nonnull self)
{
    if (self->cursorX > self->textLastCol) {
        return;
    }


    for (int i = self->cursorX + 1; i <= self->textLastCol; i++) {
        self->line[i - 1] = self->line[i];
    }
    self->line[self->textLastCol] = ' ';

    self->textLastCol--;

    rl_print_text(self, self->cursorX, (self->textLastCol + 2) - self->cursorX);
    ft_ctx_movetox(self->term, self->inputAreaFirstCol + self->cursorX + 1);

    rl_on_user_input(self);
}

// Returns true if 'ch' is a character that the user may enter: no control characters
// and no function keys, which flowterm returns as Unicode PUA code points.
static bool rl_is_text_char(int ch)
{
    return (ch >= 0x20 && (ch < 0x7f || ch > 0x9f)
        && (ch < FT_CHAR_FUNCTION_FIRST || ch > FT_CHAR_FUNCTION_LAST)) ? true : false;
}

static void rl_input_char(rl_t _Nonnull self, int ch)
{
    const int doInsert = self->flags.isInsertMode && self->cursorX < self->lineLastCol && self->cursorX <= self->textLastCol;

    if (doInsert) {
        for (int i = self->textLastCol; i >= self->cursorX; i--) {
            self->line[i + 1] = self->line[i];
        }
        self->line[self->cursorX] = ch;

        if (self->flags.hasTermInsertMode) {
            ft_ctx_insertmode(self->term, FT_ON);
            rl_print_text(self, self->cursorX, 1);
            ft_ctx_insertmode(self->term, FT_OFF);
        }
        else {
            rl_print_text(self, self->cursorX, __min(self->textLastCol + 2, self->lineLastCol + 1) - self->cursorX);
            ft_ctx_movetox(self->term, self->inputAreaFirstCol + self->cursorX + 1 + 1);
        }

        if (self->textLastCol < self->lineLastCol) {
            self->textLastCol++;
        }
    }
    else {
        self->line[self->cursorX] = ch;

        rl_print_text(self, self->cursorX, 1);

        if (self->textLastCol < self->cursorX) {
            self->textLastCol = self->cursorX;
        }
    }

    if (self->cursorX < self->lineLastCol) {
        self->cursorX++;
    }

    rl_on_user_input(self);
}

// Only invoked if a variable has changed that depends on:
// - screen width
// - prompt length
// See flags.isLayoutValid
static int rl_layout(rl_t _Nonnull self)
{
    int w, h;

    ft_ctx_screensize(self->term, &w, &h);

    self->promptX = self->lrX;

    // Every character is one column wide. Don't count the UTF-8 continuation bytes
    self->promptWidth = 0;
    for (size_t i = 0; i < self->promptLength; i++) {
        if (!__utf8_iscont(self->prompt[i])) {
            self->promptWidth++;
        }
    }

    self->inputAreaFirstCol = self->promptX + self->promptWidth;

    // The input area is at least one column wide, even if the prompt is as
    // wide as the line reader or wider (the input area is then off-screen)
    int lineLength = ((self->lrWidth >= 0) ? self->lrWidth : w) - self->promptWidth;
    if (lineLength < 1) {
        lineLength = 1;
    }
    if (lineLength > 2047) {
        errno = EINVAL;
        return -1;
    }

    if (self->lineCapacity < lineLength) {
        uint32_t* nl = realloc(self->line, lineLength * sizeof(uint32_t));

        if (nl == NULL) {
            errno = ENOMEM;
            return -1;
        }
        self->line = nl;

        char* nt = realloc(self->text, lineLength * __UTF8_MAX + 1);

        if (nt == NULL) {
            errno = ENOMEM;
            return -1;
        }
        self->text = nt;
        self->lineCapacity = lineLength;
    }

    self->lineLastCol = lineLength - 1;

    return 0;
}

const char* _Nonnull rl_readline(rl_t _Nonnull self)
{
    static const char g_app_mode_keypad[] = {
        '7', '8', '9', '-', '4', '5', '6', ',', '1', '2', '3', '\n', '0', '.', '*', '/'
    };


    self->status = RL_STATUS_OK;

    // Recalculate the layout if needed
    if (!self->flags.isLayoutValid) {
        if (rl_layout(self) < 0) {
            return "";
        }
        self->flags.isLayoutValid = 1;
    }

    // Clear the input line
    rl_clear_line(self, self->lineLastCol + 1);
    self->cursorX = 0;
    self->textLastCol = -1;

    self->isDirty = false;
    self->historyIndex = self->historyCount;
    free(self->savedLine);
    self->savedLine = NULL;


    // We have to redraw the rest of the line when we insert a character if the
    // terminal has no insert mode
    self->flags.hasTermInsertMode = (ft_ctx_hascap(self->term, FT_CAP_INSERT_MODE)) ? 1 : 0;

    // Replace mode, auto-wrap off, cursor on, reset character attributes
    ft_ctx_insertmode(self->term, FT_OFF);
    ft_ctx_autowrap(self->term, FT_OFF);
    ft_ctx_cursor(self->term, FT_ON);
    ft_ctx_resetstyle(self->term);


    // Print the prompt
    rl_print_prompt(self);
    ft_ctx_flush(self->term);


    bool done = false;
    while (!done) {
        const int ch = ft_ctx_getchar(self->term, 0);

        switch (ch) {
            case '\n':
            case FT_CHAR_KEYPAD_ENTER:
                done = true;
                break;

            case EOF:
                self->status = RL_STATUS_HUNGUP;
                done = true;
                break;

            case 3:     // Ctrl-c
                self->status = RL_STATUS_CANCELLED;
                done = true;
                break;

            case 1:     // Ctrl-a
            case FT_CHAR_HOME:
                rl_cursor_bol(self);
                break;

            case 5:     // Ctrl-e
            case FT_CHAR_END:
                rl_cursor_eol(self);
                break;

            case 8:     // Backspace
                rl_input_bs(self);
                break;
                
            case 12:    // Ctrl-l
                rl_cls(self);
                break;

            case 4:     // Ctrl-d
                if (self->flags.isEofAlways || self->textLastCol < 0) {
                    self->status = RL_STATUS_EOF;
                    done = true;
                }
                else {
                    rl_input_del(self);
                }
                break;

            case FT_CHAR_DELETE:
                rl_input_del(self);
                break;

            case 2:     // Ctrl-b
            case FT_CHAR_CURSOR_LEFT:
                rl_cursor_left(self);
                break;

            case 6:     // Ctrl-f
            case FT_CHAR_CURSOR_RIGHT:
                rl_cursor_right(self);
                break;

            case 9:     // Ctrl-i
            case FT_CHAR_INSERT:
                self->flags.isInsertMode = !self->flags.isInsertMode;
                break;

            case 16:    // Ctrl-p
            case FT_CHAR_CURSOR_UP:
                rl_history_up(self);
                break;

            case 14:    // Ctrl-n
            case FT_CHAR_CURSOR_DOWN:
                rl_history_down(self);
                break;

            case FT_CHAR_KEYPAD_7:
            case FT_CHAR_KEYPAD_8:
            case FT_CHAR_KEYPAD_9:
            case FT_CHAR_KEYPAD_MINUS:
            case FT_CHAR_KEYPAD_4:
            case FT_CHAR_KEYPAD_5:
            case FT_CHAR_KEYPAD_6:
            case FT_CHAR_KEYPAD_COMMA:
            case FT_CHAR_KEYPAD_1:
            case FT_CHAR_KEYPAD_2:
            case FT_CHAR_KEYPAD_3:
            case FT_CHAR_KEYPAD_0:
            case FT_CHAR_KEYPAD_PERIOD:
            case FT_CHAR_KEYPAD_MUL:
            case FT_CHAR_KEYPAD_DIV:
                rl_input_char(self, g_app_mode_keypad[ch - FT_CHAR_KEYPAD_7]);
                break;

            default:
                if (rl_is_text_char(ch)) {
                    rl_input_char(self, ch);
                }
                break;
        }

        ft_ctx_flush(self->term);
    }


    // Replace mode, auto-wrap on, reset character attributes
    ft_ctx_insertmode(self->term, FT_OFF);
    ft_ctx_autowrap(self->term, FT_ON);
    ft_ctx_resetstyle(self->term);
    ft_ctx_flush(self->term);

    if (self->status == RL_STATUS_CANCELLED || self->status == RL_STATUS_EOF) {
        return "";
    }

    rl_convert_text(self, 0, self->textLastCol + 1);
    rl_push_history(self, self->text);

    return self->text;
}

int rl_status(rl_t _Nonnull self)
{
    return self->status;
}
