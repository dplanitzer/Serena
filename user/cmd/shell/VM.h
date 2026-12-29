// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef VM_h
#define VM_h

#include "Errors.h"
#include "EnvironCache.h"
#include "NameTable.h"
#include "OpStack.h"
#include "RunStack.h"
#include <readline.h>
#include <stdbool.h>
#include <stdio.h>


// A frame describes the invocation of a command. The arguments, including the name
// of the command, are on the value stack:
//
//            |  temporaries of the command  |
//            |  argument n-1                |
//            |  ...                         |
//   args ->  |  argument 0                  |
//            |  name of the command         |
//            |  values of the caller        |
//
// Who does what:
// - the caller pushes the name and then the arguments. Each one is exactly one value
// - VM_Call() creates the frame and calls the handler of the command
// - the handler may read and convert the arguments in place, but it may not pop
//   them. It may push temporaries and it doesn't have to pop them. It may set a
//   result and an exit status. The result is Void and the status is 0 if it doesn't
// - VM_Call() pops the temporaries, the arguments and the name and pushes the result
//
// Values on the stack do not move. So pointers to them are good until they are popped.
//
// The arguments have the type that they had in the script. The name is always a string.
// An argument that starts with unquoted text has the flag kValueFlag_Word. Note that this
// is the only way to tell whether '-n' is an option or just a string.
typedef struct Frame {
    struct Frame* _Nullable caller;
    const char* _Nonnull    name;
    Value* _Nonnull         args;
    size_t                  argc;       // Number of arguments without the name
    Value                   result;
    int                     status;
} Frame;


typedef struct CDEntry {
    struct CDEntry* _Nullable   prev;
    char* _Nonnull              path;
} CDEntry;


// The state of a running script. There may be more than one VM. A VM is not safe to
// use by more than one vcpu at the same time.
typedef struct VM {
    OpStack* _Nonnull       opStack;
    RunStack* _Nonnull      runStack;
    NameTable* _Nonnull     nameTable;
    EnvironCache* _Nonnull  environCache;
    Frame* _Nullable        currentFrame;
    char* _Nullable         failedCommand;  // Name of the command that has stopped the script with an error
    const char* _Nullable   stackLimit;     // See stack_limit()
    FILE* _Nonnull _Weak    out;            // Commands write their output to this stream. It is stdout by default

    rl_t _Weak              lineReader;
    CDEntry* _Nullable      cdStackTos;
    bool                    isInteractive;
    bool                    isLoginShell;   // Shell was started with --login
} VM;


extern VM* _Nonnull VM_Create(void);
extern void VM_Destroy(VM* _Nullable self);

// Prepares the VM for the execution of a script. This has to be called on the vcpu that
// will execute the script.
extern void VM_Begin(VM* _Nonnull self, bool isInteractive);

// Drops everything that the script has left on the value stack.
extern void VM_End(VM* _Nonnull self);

// Calls the command whose name and 'argc' arguments are on top of the value stack.
// Replaces them with the result of the command and returns the exit status of the
// command in 'pOutStatus'. Runs an external command if there is no builtin command
// with this name or if 'isForcedExternal' is true.
//
// Returns an error if the script can not go on. There is no result in this case. Note
// that a command that has failed on its own terms, e.g. because a file doesn't exist,
// is not an error. It returns an exit status != 0.
extern int VM_Call(VM* _Nonnull self, size_t argc, bool isForcedExternal, int* _Nonnull pOutStatus);


//
// For use by command handlers
//
// A command writes its output to 'vm->out' and never directly to stdout. The stream may
// not be connected to the terminal. Use the output functions of libflowterm only for
// things that make no sense without a terminal, e.g. colors, and only if 'vm->out' is
// 'termout'. Errors go to stderr.
//

// Set the result of the command. An existing result is replaced. A result is never a
// word, even if 'value' is one.
extern void Frame_SetResult(Frame* _Nonnull self, const Value* _Nonnull value);
extern void Frame_SetBoolResult(Frame* _Nonnull self, bool flag);
extern void Frame_SetIntegerResult(Frame* _Nonnull self, int32_t i32);
extern void Frame_SetCStringResult(Frame* _Nonnull self, const char* _Nonnull str);
extern void Frame_SetStringResult(Frame* _Nonnull self, const char* _Nonnull str, size_t len);

// Returns the number of entries that currently exist in the history.
extern int VM_GetHistoryCount(VM* _Nonnull self);

// Returns a reference to the history entry at the given index. Entries are
// ordered ascending from oldest to newest.
extern const char* _Nonnull VM_GetHistoryAt(VM* _Nonnull self, int idx);

#endif  /* VM_h */
