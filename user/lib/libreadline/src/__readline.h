// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef __READLINE_H_
#define __READLINE_H_

#include <readline.h>
#include <flowterm.h>
#include <stdbool.h>
#include <stdint.h>

struct readline {

    ft_ctx_t _Nonnull   term;

    // Prompt
    char* _Nullable prompt;
    size_t          promptLength;       // in bytes

    // Input line. Every column holds one UTF-32 character
    uint32_t* _Nonnull  line;
    char* _Nonnull  text;               // UTF-8 conversion buffer. Big enough for the whole line plus the terminating NUL
    int             lineCapacity;       // in characters
    int             lineLastCol;        // last column in line buffer that can hold data
    int             textLastCol;        // last column of what the user has entered so far
    int             cursorX;            // current cursor X position in line

    // Geometry (everything is zero based)
    int             lrX;                // initialized by CalcLayout()
    int             lrWidth;
    int             promptX;
    int             promptWidth;
    int             inputAreaFirstCol;

    // History buffer
    char* _Nullable savedLine;  // Line saved if 'line' was dirty when user hits crsr-up/down
    bool            isDirty;
    int             status;     // RL_STATUS_XXX

    char** _Nullable    history;
    size_t              historyCapacity;
    size_t              historyCount;
    size_t              historyIndex;

    // Editor modes
    struct __Flags {
        unsigned int    isInsertMode:1;
        unsigned int    hasTermInsertMode:1;
        unsigned int    isLayoutValid:1;
        unsigned int    isEofAlways:1;      // RL_FLAG_EOF_ALWAYS
        unsigned int    reserved:28;
    }                   flags;
};


#endif  /* __READLINE_H_ */
