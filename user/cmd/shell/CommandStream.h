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
// shell isn't involved in this case. It writes everything else to a pipe:
//
// - string:  as it is, but with a newline at the end
// - array:   every element on a line of its own
// - null:    nothing
// - stream:  as it is
//
// The commands of a pipe belong to the same process group.
extern int CommandStream_Create(struct VM* _Nonnull vm, const char* _Nonnull name, const char* _Nonnull path, char* _Nullable * _Nonnull argv, const Value* _Nullable input, bool hasOutput, Stream* _Nullable * _Nonnull pOutStream);

// Waits until a command without an output stream is done. Writes the input to the command until
// then.
extern int CommandStream_Run(Stream* _Nonnull stream);

#endif  /* CommandStream_h */
