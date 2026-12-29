// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Redirector_h
#define Redirector_h

#include "VM.h"

// Redirects the standard streams of the commands that a VM executes to files. This applies
// to builtin and external commands. Lives on the stack.
typedef struct Redirector {
    FILE* _Nonnull      savedOut;
    ft_ctx_t _Nonnull   savedTerm;
    int                 savedInFd;
    int                 savedOutFd;
    int                 savedErrFd;

    FILE* _Nullable     files[3];
    size_t              fileCount;
    ft_ctx_t _Nullable  term;
} Redirector;


extern void Redirector_Begin(Redirector* _Nonnull self, VM* _Nonnull vm);

// Opens the file 'path' and connects it to the streams 'streams' (kStream_XXX). Every
// stream may only be redirected once.
extern int Redirector_Redirect(Redirector* _Nonnull self, VM* _Nonnull vm, unsigned int streams, bool isAppend, const char* _Nonnull path);

// Closes the files and restores the original streams. Returns an error if some of the
// output could not be written.
extern int Redirector_End(Redirector* _Nonnull self, VM* _Nonnull vm);

#endif  /* Redirector_h */
