//
//  ArgumentVector.c
//  sh
//
//  Created by Dietmar Planitzer on 7/14/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "ArgumentVector.h"
#include "Utilities.h"
#include <string.h>
#include <ext/stdio.h>


#define INITIAL_TEXT_CAPACITY  256
#define INITIAL_ARGV_CAPACITY  8

ArgumentVector* _Nonnull ArgumentVector_Create(void)
{
    ArgumentVector* self = calloc(1, sizeof(ArgumentVector));

    self->text = malloc(INITIAL_TEXT_CAPACITY * sizeof(char));
    self->textCapacity = INITIAL_TEXT_CAPACITY;
    self->argv = malloc(INITIAL_ARGV_CAPACITY * sizeof(char*));
    self->argvCapacity = INITIAL_ARGV_CAPACITY;
    self->argOffsets = malloc(INITIAL_ARGV_CAPACITY * sizeof(size_t));
    self->argOffsetsCapacity = INITIAL_ARGV_CAPACITY;

    self->text[0] = '\0';
    self->argv[0] = NULL;

    return self;
}

void ArgumentVector_Destroy(ArgumentVector* _Nullable self)
{
    if (self) {
        free(self->text);
        self->text = NULL;
        self->textCapacity = 0;
        self->textCount = 0;

        free(self->argv);
        self->argv = NULL;
        self->argvCapacity = 0;

        free(self->argOffsets);
        self->argOffsets = NULL;
        self->argOffsetsCapacity = 0;

        free(self);
    }
}

// Opens the argument vector stream for writing and removes all existing argument
// data.
void ArgumentVector_Open(ArgumentVector* _Nonnull self)
{
    self->textCount = 0;
    self->argc = 0;
    self->argStart = 0;
    self->argv[0] = NULL;
}

// Appends data to the current argument.
void ArgumentVector_AppendCharacter(ArgumentVector* _Nonnull self, char ch)
{
    ArgumentVector_AppendBytes(self, &ch, 1);
}

void ArgumentVector_AppendString(ArgumentVector* _Nonnull self, const char* _Nonnull str)
{
    ArgumentVector_AppendBytes(self, str, strlen(str));
}

void ArgumentVector_AppendBytes(ArgumentVector* _Nonnull self, const char* _Nonnull buf, size_t len)
{
    if (len > 0) {
        if (self->textCount + len > self->textCapacity) {
            const size_t  newCapacity = __Ceil_PowerOf2(self->textCount + len, 256);
            char* newText = realloc(self->text, newCapacity * sizeof(char));

            self->text = newText;
            self->textCapacity = newCapacity;
        }

        memcpy(&self->text[self->textCount], buf, len * sizeof(char));
        self->textCount += len;
    }
}

static void _ArgumentVector_AppendArgOffset(ArgumentVector* _Nonnull self, size_t offset)
{
    if (self->argc == self->argOffsetsCapacity) {
        const int newCapacity = self->argOffsetsCapacity * 2;

        self->argOffsets = realloc(self->argOffsets, newCapacity * sizeof(size_t));
        self->argOffsetsCapacity = newCapacity;
    }

    self->argOffsets[self->argc++] = offset;
}

// Marks the end of the current argument and creates a new argument.
void ArgumentVector_EndOfArg(ArgumentVector* _Nonnull self)
{
    ArgumentVector_AppendCharacter(self, '\0');
    _ArgumentVector_AppendArgOffset(self, self->argStart);
    self->argStart = self->textCount;
}

// Closes the argument vector stream. You may call GetArgc() and GetArgv() after
// closing the stream.
void ArgumentVector_Close(ArgumentVector* _Nonnull self)
{
    if (self->textCount > self->argStart) {
        // End the current argument if anything has been written to it; otherwise
        // there's nothing to end and we don't want to add an empty extra arg
        ArgumentVector_EndOfArg(self);
    }

    // The text buffer won't move anymore. Build the argv table
    if (self->argc + 1 > self->argvCapacity) {
        const int newCapacity = self->argc + 1;

        self->argv = realloc(self->argv, newCapacity * sizeof(char*));
        self->argvCapacity = newCapacity;
    }

    for (int i = 0; i < self->argc; i++) {
        self->argv[i] = &self->text[self->argOffsets[i]];
    }
    self->argv[self->argc] = NULL;
}
#if 0
void ArgumentVector_Print(ArgumentVector* _Nonnull self)
{
    for(int i = 0; i < ArgumentVector_GetArgc(self); i++) {
        iprintf("[%d]: '%s'\n", i, ArgumentVector_GetArgv(self)[i]);
    }
}
#endif
