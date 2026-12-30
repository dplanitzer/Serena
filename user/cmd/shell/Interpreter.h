// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Interpreter_h
#define Interpreter_h

#include "Script.h"
#include "VM.h"

struct CommandArithmetic;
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
    struct CommandArithmetic* _Nullable _Weak   detachable;     // The user may turn this command, and the ones to its left in the pipe, into a job with Ctrl-Z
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

// Returns true if 'expr' is an external command or a pipe of external commands. Returns false if
// this isn't obvious, e.g. because the name of the command is in a variable.
extern bool Interpreter_IsExternalCommand(InterpreterRef _Nonnull self, const struct Expression* _Nonnull expr);

// Tells the user which jobs have ended or were suspended with Ctrl-Z since the last call. A job is
// a background command that was started at the prompt.
extern void Interpreter_ReportJobs(InterpreterRef _Nonnull self);

// Stops all background commands. Call this before the shell exits.
extern void Interpreter_StopBackground(InterpreterRef _Nonnull self);

#endif  /* Interpreter_h */
