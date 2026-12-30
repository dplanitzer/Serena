// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef VM_h
#define VM_h

#include "Errors.h"
#include "EnvironCache.h"
#include "Interrupt.h"
#include "NameTable.h"
#include "OpStack.h"
#include "RunStack.h"
#include <flowterm.h>
#include <readline.h>
#include <stdbool.h>
#include <stdio.h>
#include <serena/types.h>


// What should happen to the output of a command
typedef enum CaptureMode {
    kCapture_None = 0,          // It goes to the output stream of the VM
    kCapture_Value,             // It becomes the result of the command
    kCapture_Stream             // Same, but the result may be a stream. The next command in a pipe asks for this
} CaptureMode;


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
//   result. The result is Void if it doesn't. It calls Frame_SetError() if it fails
// - VM_Call() pops the temporaries, the arguments and the name and pushes the result
//
// Values on the stack do not move. So pointers to them are good until they are popped.
//
// The result may always be a stream. VM_Call() turns it into a normal value if necessary.
//
// The arguments have the type that they had in the script. The name is always a string.
// An argument that starts with unquoted text has the flag kValueFlag_Word. Note that this
// is the only way to tell whether '-n' is an option or just a string.
typedef struct Frame {
    struct Frame* _Nullable caller;
    const char* _Nonnull    name;
    Value* _Nonnull         args;
    size_t                  argc;       // Number of arguments without the name
    CaptureMode             capture;
    Value* _Nullable        input;      // What the command to the left in a pipe has produced. May be a stream. NULL if there is no such command
    bool                    isInputTaken;   // 'input' is a stream that somebody else reads now
    Value                   result;
    int                     status;     // Exit status. 0 means success
    char* _Nullable         message;    // Describes the error if status != 0. May be NULL
} Frame;


// Describes the error that is currently on its way up to the closest 'catch'.
typedef struct Exception {
    char* _Nullable command;    // Name of the command that has failed. NULL if it wasn't a command
    char* _Nullable message;    // NULL means that the error code says it all
    int             status;     // Exit status of the command. 0 if it wasn't a command
    int             line;       // Line of the innermost expression that has failed. 0 if not known yet
    bool            isReported; // An external command has already told the user what went wrong
} Exception;


// Runs the body of a function. The arguments are in the frame.
typedef int (*FunctionCallback)(void* _Nonnull context, Frame* _Nonnull f, struct Function* _Nonnull function);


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
    Exception               exception;      // Only meaningful while an error is propagated
    const char* _Nullable   stackLimit;     // See stack_limit()
    FILE* _Nonnull _Weak    out;            // Commands write their output to this stream. It is stdout by default
    ft_ctx_t _Nonnull _Weak term;           // Terminal context for 'out'. Ignores colors, etc. if 'out' isn't connected to a terminal
    int                     inFd;           // stdin, stdout and stderr of external commands. The output of a command that is captured goes to a pipe instead
    int                     outFd;
    int                     errFd;
    struct FileStream* _Nullable _Weak  fileStreams;    // All open file streams
    FILE* _Nullable         captureOut;     // Memory stream that is reused to capture the output of builtin commands
    ft_ctx_t _Nullable      captureTerm;    // Terminal context for 'captureOut'

    Interrupt               interrupt;      // Tells the interpreter and the commands to stop
    dir_t _Nullable         wd;             // Relative paths start here. NULL means the current directory of the process, which only the foreground VM may use and change
    char* _Nullable         wdPath;         // Absolute path of 'wd'

    FunctionCallback _Nullable  functionCallback;   // The interpreter
    void* _Nullable _Weak       functionContext;

    rl_t _Weak              lineReader;
    CDEntry* _Nullable      cdStackTos;
    bool                    isInteractive;
    bool                    isLoginShell;   // Shell was started with --login
    bool                    isBackground;   // Runs a background command. The terminal and the process belong to the foreground VM
    bool                    canDetach;      // The user may turn the external command that is called next into a job with Ctrl-Z
    struct Stream* _Nullable    detachedStream; // The command that the user has suspended with Ctrl-Z. See CommandStream_Run()
    bool                    hasOuterInput;  // The function that has started this background command is part of a pipe
    int                     nullFd;         // Background VM: stdin of external commands. -1 if there is none
    ft_ctx_t _Nullable      ownTerm;        // Background VM: a terminal context may only be used by a single vcpu
} VM;


extern VM* _Nonnull VM_Create(void);
// Creates a VM for a background command. It inherits the directory, the output streams, the
// functions and a read-only copy of the visible variables from 'parent'. Has to be called on
// the vcpu that runs the parent. Returns an error if this isn't possible.
extern int VM_CreateBackground(const VM* _Nonnull parent, VM* _Nullable * _Nonnull pOutSelf);

extern void VM_Destroy(VM* _Nullable self);

// Prepares the VM for the execution of a script. This has to be called on the vcpu that
// will execute the script.
extern void VM_Begin(VM* _Nonnull self, bool isInteractive);

// Drops everything that the script has left on the value stack.
extern void VM_End(VM* _Nonnull self);

// Calls the command whose name and 'argc' arguments are on top of the value stack.
// Replaces them with the result of the command. Runs an external command if there is no
// builtin command or function with this name or if 'isForcedExternal' is true.
//
// The script needs the value of the command if 'capture' is not kCapture_None. In this case, the
// output of an external command becomes its result, which is always a string. A builtin
// command keeps its own result if it has one. Otherwise its output becomes the result if
// there is any. A single newline at the end of the output is removed.
//
// 'input' is what the command to the left in a pipe has produced. It has to stay valid until
// this function returns. It is an error if the command doesn't read its input.
//
// Returns an error and fills in the exception if the command has failed. There is no
// result in this case. The error is ECMDFAILED if the command has returned an exit
// status != 0.
extern int VM_Call(VM* _Nonnull self, size_t argc, bool isForcedExternal, CaptureMode capture, Value* _Nullable input);

// Replaces the current exception. Takes ownership of 'message', which has to be allocated with
// malloc(). Always returns ERAISED.
extern int VM_RaiseException(VM* _Nonnull self, const char* _Nullable command, char* _Nullable message, int status, bool isReported);

// Reports the exception 'err' to the user. An external command that has failed already printed
// a message. So this only points out where it happened in a script and stays quiet if the user
// has entered the command at the prompt.
extern void VM_PrintException(VM* _Nonnull self, int err, bool isInteractive);

// Forgets about the current exception.
extern void VM_ClearException(VM* _Nonnull self);


//
// For use by command handlers
//
// A command writes its output to 'vm->out' and never directly to stdout. The stream may
// not be connected to the terminal. Pass 'vm->term' to the functions of libflowterm. They
// ignore things that make no sense without a terminal, e.g. colors. Only a command that
// always talks to the user should use the default context.
//
// A command passes 'vm->wd' to all functions that expect a path. It checks 'vm->interrupt' if
// it does something that may take a long time.
//
// A command does not print its errors. They become an exception and the script may
// handle or ignore it.
//

// Set the result of the command. An existing result is replaced. A result is never a
// word, even if 'value' is one.
extern void Frame_SetResult(Frame* _Nonnull self, const Value* _Nonnull value);
extern void Frame_SetBoolResult(Frame* _Nonnull self, bool flag);
extern void Frame_SetIntegerResult(Frame* _Nonnull self, int32_t i32);
extern void Frame_SetCStringResult(Frame* _Nonnull self, const char* _Nonnull str);
extern void Frame_SetStringResult(Frame* _Nonnull self, const char* _Nonnull str, size_t len);

// Turns the captured output of a command into its result. Removes a single newline from
// the end.
extern void Frame_SetOutputResult(Frame* _Nonnull self, const char* _Nonnull str, size_t len);

// Returns the value that the command should work on. This is 'arg' if it isn't NULL and the
// input of the pipe otherwise, which may be a stream. Returns NULL and marks the command as
// failed if there are both or if there is none. The error message is 'missingHelp' if there is
// none.
extern const Value* _Nullable Frame_GetSource(Frame* _Nonnull self, const Value* _Nullable arg, const char* _Nonnull missingHelp);

// Returns true if this is not a background VM. Marks the command as failed and returns false
// otherwise. Use this if a command only makes sense in the foreground.
extern bool Frame_CheckForeground(Frame* _Nonnull self, const VM* _Nonnull vm);

// Marks the command as failed and sets the error message. The message should not include
// the name of the command. It is added to the existing message if there is already one.
// The exit status is EXIT_FAILURE unless the command has already set a different one.
extern void Frame_SetError(Frame* _Nonnull self, const char* _Nonnull format, ...);

// Same as above with a message of the form "path: description of the error 'err'".
extern void Frame_SetErrno(Frame* _Nonnull self, const char* _Nullable path, int err);

// Returns the number of entries that currently exist in the history.
extern int VM_GetHistoryCount(VM* _Nonnull self);

// Returns a reference to the history entry at the given index. Entries are
// ordered ascending from oldest to newest.
extern const char* _Nonnull VM_GetHistoryAt(VM* _Nonnull self, int idx);

#endif  /* VM_h */
