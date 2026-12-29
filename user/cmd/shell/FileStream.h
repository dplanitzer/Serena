// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef FileStream_h
#define FileStream_h

#include "Stream.h"

struct VM;


// Creates a stream that reads the file 'path'. Exceptions are raised in the name of the
// command 'name'. Returns an error if the file can not be opened.
extern int FileStream_Create(struct VM* _Nonnull vm, const char* _Nonnull name, const char* _Nonnull path, Stream* _Nullable * _Nonnull pOutStream);

// Returns true if a stream is still reading from the file 'path'. Check this before you open
// a file for writing. 'load a | save to a' would destroy the file otherwise.
extern bool FileStream_IsReading(const struct VM* _Nonnull vm, const char* _Nonnull path);

#endif  /* FileStream_h */
