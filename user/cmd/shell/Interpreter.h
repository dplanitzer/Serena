// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Interpreter_h
#define Interpreter_h

#include "Script.h"
#include "VM.h"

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
} Interpreter;
typedef Interpreter* InterpreterRef;


// Creates an interpreter that runs scripts on the given VM. The caller keeps the
// ownership of the VM.
extern InterpreterRef _Nonnull Interpreter_Create(VM* _Nonnull vm);
extern void Interpreter_Destroy(InterpreterRef _Nullable self);

// Interprets 'pScript' and executes all its statements.
extern int Interpreter_Execute(InterpreterRef _Nonnull self, Script* _Nonnull script, ExecuteOptions options);

#endif  /* Interpreter_h */
