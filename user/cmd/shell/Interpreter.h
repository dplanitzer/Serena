// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Interpreter_h
#define Interpreter_h

#include "Script.h"
#include "VM.h"

struct Expression;
struct JobScope;

typedef enum ExecuteOptions {
    kExecute_PushScope = 1,     // Push a scope before running the script and pop it afterwards
    kExecute_Interactive = 2,   // Interactive mode. I.e. print the result of (the last expression of) the script
} ExecuteOptions;


typedef struct Interpreter {
    VM* _Nonnull _Weak  vm;
    int32_t             loopNestingCount;
    CaptureMode         loopCapture;        // Applies to the value of the innermost loop
    CaptureMode         functionCapture;    // Applies to the value of the active function
    bool                isInFunction;
    struct Script* _Nullable _Weak  script;     // The code that is currently executed belongs to this script
    struct JobScope* _Nonnull _Weak jobScope;   // Innermost scope that waits for its background commands
    struct JobScope* _Nonnull       promptScope;    // Used for the lines that the user enters. Exists as long as the interpreter
} Interpreter;
typedef Interpreter* InterpreterRef;


// Creates an interpreter that runs scripts on the given VM. The caller keeps the
// ownership of the VM.
extern InterpreterRef _Nonnull Interpreter_Create(VM* _Nonnull vm);
extern void Interpreter_Destroy(InterpreterRef _Nullable self);

// Interprets 'pScript' and executes all its statements.
extern int Interpreter_Execute(InterpreterRef _Nonnull self, Script* _Nonnull script, ExecuteOptions options);

// Executes the background command 'expr' that belongs to 'script'. The VM of the interpreter has
// to be a background VM. The exception stays in the VM if this returns an error.
extern int Interpreter_ExecuteBackground(InterpreterRef _Nonnull self, Script* _Nonnull script, struct Expression* _Nonnull expr);

// Returns the error of a background command that was started at the prompt and that has failed
// in the meantime. The exception is in the VM. Returns 0 if there is none.
extern int Interpreter_TakePromptFailure(InterpreterRef _Nonnull self);

// Stops all background commands. Call this before the shell exits.
extern void Interpreter_StopBackground(InterpreterRef _Nonnull self);

#endif  /* Interpreter_h */
