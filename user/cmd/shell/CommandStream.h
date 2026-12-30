// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef CommandStream_h
#define CommandStream_h

#include "Stream.h"

struct VM;


// Starts the external command 'path'. The stream produces the output of the command if
// 'hasOutput' is true. Otherwise the command writes to the output descriptor of the VM and the
// caller has to call CommandStream_Run().
//
// 'input' is what the command reads from its stdin. The command uses the input descriptor of
// the VM if it is NULL. The output of another command is connected directly to stdin. The
// shell isn't involved in this case. It writes everything else to a pipe.
// See TextReader. A string ends with a newline.
//
// The commands of a pipe belong to the same process group.
extern int CommandStream_Create(struct VM* _Nonnull vm, const char* _Nonnull name, const char* _Nonnull path, char* _Nullable * _Nonnull argv, const Value* _Nullable input, bool hasOutput, Stream* _Nullable * _Nonnull pOutStream);

// Waits until a command without an output stream is done. Writes the input to the command until
// then.
//
// The user may suspend the command with Ctrl-Z if 'canDetach' is true and if the shell isn't
// involved in the pipe. The function returns 0 and sets 'pOutIsDetached' to true in this case.
// The command and the ones to its left are suspended. Call the function again to continue to wait.
extern int CommandStream_Run(Stream* _Nonnull stream, bool canDetach, bool* _Nonnull pOutIsDetached);

// Lets a suspended command and the ones to its left continue.
extern void CommandStream_Resume(Stream* _Nonnull stream);

// Moves the command and the ones to its left to the VM 'vm'. Nobody else may use the streams
// or one of the VMs at the same time.
extern void CommandStream_MoveToVM(Stream* _Nonnull stream, struct VM* _Nonnull vm);

#endif  /* CommandStream_h */
