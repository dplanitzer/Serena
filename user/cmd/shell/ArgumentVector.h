// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef ArgumentVector_h
#define ArgumentVector_h

#include <stdlib.h>

// Arguments are stored back-to-back in 'text'. While the vector is open, only
// the offset of each argument is recorded because 'text' may move when it grows.
// The argv table is built from these offsets when the vector is closed.
typedef struct ArgumentVector {
    struct ArgumentVector* _Nullable    next;   // For use by the owner of the vector

    char**  argv;
    int     argvCapacity;
    int     argc;

    size_t* argOffsets;
    int     argOffsetsCapacity;

    char*   text;
    size_t  textCapacity;
    size_t  textCount;

    size_t  argStart;       // Offset of the current argument in 'text'
} ArgumentVector;


extern ArgumentVector* _Nonnull ArgumentVector_Create(void);
extern void ArgumentVector_Destroy(ArgumentVector* _Nullable self);

#define ArgumentVector_GetArgc(__self) (__self)->argc
#define ArgumentVector_GetArgv(__self) (__self)->argv

// Opens the argument vector stream for writing and removes all existing argument
// data.
extern void ArgumentVector_Open(ArgumentVector* _Nonnull self);

// Appends data to the current argument.
extern void ArgumentVector_AppendCharacter(ArgumentVector* _Nonnull self, char ch);
extern void ArgumentVector_AppendString(ArgumentVector* _Nonnull self, const char* _Nonnull str);
extern void ArgumentVector_AppendBytes(ArgumentVector* _Nonnull self, const char* _Nonnull buf, size_t len);

// Marks the end of the current argument and creates a new argument.
extern void ArgumentVector_EndOfArg(ArgumentVector* _Nonnull self);

// Closes the argument vector stream. You may call GetArgc() and GetArgv() after
// closing the stream.
extern void ArgumentVector_Close(ArgumentVector* _Nonnull self);

//extern void ArgumentVector_Print(ArgumentVector* _Nonnull self);

#endif  /* ArgumentVector_h */
