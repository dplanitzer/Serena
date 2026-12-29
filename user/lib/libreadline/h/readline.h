// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef _READLINE_H_
#define _READLINE_H_

#include <_cmndef.h>
#include <stddef.h>

struct ft_ctx;


// Tag to mark a rl_create_info structure
#define RL_CREATE_STRUCT_TAG    0

// Line reader input line should be as wide as the terminal screen
#define RL_SCREEN_WIDTH -1

// Tells why rl_readline() has returned
#define RL_STATUS_OK        0   // The user has entered a line
#define RL_STATUS_CANCELLED 1   // The user has pressed Ctrl-C
#define RL_STATUS_EOF       2   // The user has pressed Ctrl-D to end the input
#define RL_STATUS_HUNGUP    3   // The input has reached its end or can not be read anymore. Trying again is pointless

// Flags for rl_create_info.flags
#define RL_FLAG_EOF_ALWAYS  1   // Ctrl-D ends the input even if the user has already entered some text

// Flags to indicate what has changed when doing a rl_notify() call
#define RL_NOTIFY_SCREEN_CHANGED    1   // Screen width or height has changed


typedef struct rl_create_info {
    int                         tag;            // RL_CREATE_STRUCT_TAG
    unsigned int                flags;          // RL_FLAG_XXX
    size_t                      max_history_count;
    int                         x;
    int                         width;
    const char* _Nullable       prompt;
    struct ft_ctx* _Nullable    term;           // Terminal context (ft_ctx_t). NULL means the default context
} rl_create_info_t;


struct readline;
typedef struct readline* rl_t;


// Create a new line reader. The line reader spans a single row which shows the
// prompt on the left side and an input field to the right of the prompt. The
// left edge of the prompt appears at 'x' and the line reader is 'width' columns
// wide (prompt + input line length). Pass RL_SCREEN_WIDTH as 'width' to
// make the line reader as wide as the screen. Note that 'x' is zero based.
// The line reader uses the terminal context 'term'. The context has to stay alive until
// the line reader is destroyed. Call ft_init() first if you want to use the default
// context.
extern rl_t _Nullable rl_create(const rl_create_info_t* _Nonnull info);

// Frees all resources allocated by 'self'.
extern void rl_destroy(rl_t _Nullable self);


// Shows the prompt in the line in which the cursor currently resides and then
// blocks the caller until the user has entered a line and pressed the return
// or enter key. This function returns a pointer to the string that the user
// has entered. The string is UTF-8 encoded. Every Unicode code point takes up one
// column in the input line: combining and double-width characters are not supported.
// The caller should copy the string and not manipulate it.
//
// Ctrl-C cancels the input. Ctrl-D ends the input if the line is empty and deletes the
// character under the cursor otherwise. It always ends the input if the line reader was
// created with RL_FLAG_EOF_ALWAYS. An empty string is returned in both cases and nothing
// is added to the history. Note that this only works if the terminal passes Ctrl-C and
// Ctrl-D through as ordinary characters. Use rl_status() to find out why the function
// has returned.
extern const char* _Nonnull rl_readline(rl_t _Nonnull self);

// Returns why the last call to rl_readline() has returned (RL_STATUS_XXX).
extern int rl_status(rl_t _Nonnull self);


// Sets the prompt to the string 'str'. The string is copied. Note that the
// string may contain escape sequences.
extern void rl_set_prompt(rl_t _Nonnull self, const char* _Nonnull str);


// Call this function with an appropriate set of flags to inform the line reader
// that something about the environment has changed and that it should update its
// internal state accordingly. I.e. call this when the console screen size has
// changed.
extern void rl_notify(rl_t _Nonnull self, int flags);


// Returns the number of entries currently stored in the history.
extern size_t rl_history_count(rl_t _Nonnull self);

// Returns a read-only reference to the string that represents the 'idx' history
// entry. The caller should copy this string.
extern const char* _Nullable rl_history_at(rl_t _Nonnull self, size_t idx);

#endif  /* _READLINE_H_ */
