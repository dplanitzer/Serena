// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Parser_h
#define Parser_h

#include "Lexer.h"
#include "Script.h"
#include "Errors.h"


typedef struct Parser {
    Lexer                                   lexer;
    Script* _Nullable /*Weak*/              script;
    ConstantsPool* _Nullable /*Weak*/       constantsPool;
    StackAllocatorRef _Nullable /*Weak*/    allocator;
    const char* _Nullable                   stackLimit;     // See stack_limit()
    bool                                    usesInput;      // Set when $input appears
    bool                                    keepsSource;    // Store the source code of all expressions and not just the one of background commands
} Parser;


extern Parser* _Nonnull Parser_Create(void);
extern void Parser_Destroy(Parser* _Nullable self);

// Parses the text 'text' and updates the script object 'script' to reflect the
// result of parsing 'text'.
extern int Parser_Parse(Parser* _Nonnull self, const char* _Nonnull text, Script* _Nonnull script);

#endif  /* Parser_h */
