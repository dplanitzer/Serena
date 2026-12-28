// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Interpreter_h
#define Interpreter_h

#include "Script.h"
#include "ArgumentVector.h"
#include "EnvironCache.h"
#include "NameTable.h"
#include "OpStack.h"
#include "RunStack.h"
#include "StackAllocator.h"
#include <readline.h>

typedef enum ExecuteOptions {
    kExecute_PushScope = 1,     // Push a scope before running the script and pop it afterwards
    kExecute_Interactive = 2,   // Interactive mode. I.e. print the result of (the last expression of) the script
} ExecuteOptions;


typedef struct CDEntry {
    struct CDEntry* _Nullable   prev;
    char* _Nonnull              path;
} CDEntry;


typedef struct Interpreter {
    StackAllocatorRef _Nonnull  allocator;
    
    rl_t _Weak                  lineReader;
    NameTable* _Nonnull         nameTable;
    OpStack* _Nonnull           opStack;
    RunStack* _Nonnull          runStack;
    EnvironCache* _Nonnull      environCache;
    ArgumentVector* _Nullable   argumentVector;         // Arguments of the command that is currently being executed
    ArgumentVector* _Nullable   cachedArgumentVectors;  // Unused argument vectors. Threaded through vector->next
    CDEntry* _Nullable          cdStackTos;

    const char* _Nullable       stackLimit;     // See stack_limit()
    int32_t                     loopNestingCount;
    bool                        isInteractive;
    bool                        isLoginShell;   // Shell was started with --login
} Interpreter;
typedef Interpreter* InterpreterRef;


extern InterpreterRef _Nonnull Interpreter_Create(rl_t _Nonnull lineReader, bool isLoginShell);
extern void Interpreter_Destroy(InterpreterRef _Nullable self);

// Interprets 'pScript' and executes all its statements.
extern int Interpreter_Execute(InterpreterRef _Nonnull self, Script* _Nonnull script, ExecuteOptions options);

//
// For use by command callbacks
//

extern int Interpreter_IterateVariables(InterpreterRef _Nonnull self, RunStackIterator _Nonnull cb, void* _Nullable context);

extern int Interpreter_GetHistoryCount(InterpreterRef _Nonnull self);
extern const char* _Nonnull Interpreter_GetHistoryAt(InterpreterRef _Nonnull self, int idx);

#endif  /* Interpreter_h */
