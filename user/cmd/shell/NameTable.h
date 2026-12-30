// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef NameTable_h
#define NameTable_h

#include "Errors.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

struct Frame;
struct Function;
struct Script;
struct VM;

// See VM.h for what a command may expect and what it has to do.
typedef int (*CommandCallback)(struct VM* _Nonnull vm, struct Frame* _Nonnull f);


typedef struct Name {
    struct Name* _Nullable      next;       // Next name in hash chain
    CommandCallback _Nullable   cb;         // Builtin command. NULL if this is a function
    bool                        readsInput; // The builtin command reads the input of a pipe
    bool                        takesPatterns;  // The builtin command receives patterns like '*.txt' as they are
    struct Function* _Nullable  function;   // Belongs to 'script'
    struct Script* _Nullable    script;     // Retained
    char                        name[1];
} Name;


typedef struct Namespace {
    struct Namespace* _Nullable parent;
    Name **                     hashtable;
    size_t                      hashtableCapacity;
    int                         level;
} Namespace;

typedef struct NameTable {
    Namespace* _Nonnull currentNamespace;
} NameTable;


typedef int (*NameTableIterator)(void* _Nullable context, const Name* _Nonnull name, int level, bool* _Nonnull pOutDone);


extern NameTable* _Nonnull NameTable_Create(void);
extern void NameTable_Destroy(NameTable* _Nullable self);

extern void NameTable_PushNamespace(NameTable* _Nonnull self);
extern int NameTable_PopNamespace(NameTable* _Nonnull self);

// Looks through the namespaces on the namespace stack and returns the top-most
// definition of the name 'name'.
extern Name* _Nullable NameTable_GetName(NameTable* _Nonnull self, const char* _Nonnull name);

// Iterates all name definitions. Note that this includes names in a lower
// namespace scope that are shadowed in a higher namespace scope. The callback
// has to resolve this ambiguity itself. It may use the provided scope level
// to do this. That said, this function guarantees that symbols are iterated
// starting in the current scope and moving towards the bottom scope. It also
// guarantees that all names of a scope X are iterated before the names of
// the parent scope X-1 are iterated. The iteration continues until the callback
// either returns with an error or it sets 'pOutDone' to true. Note that
// 'pOutDone' is initialized to false when the iterator is called.
extern int NameTable_Iterate(NameTable* _Nonnull self, NameTableIterator _Nonnull cb, void* _Nullable context);

// 'readsInput' says whether the command reads the input of a pipe.
extern int NameTable_DeclareName(NameTable* _Nonnull self, const char* _Nonnull name, CommandCallback _Nonnull cb, bool readsInput);

// Declares a function of the script 'script' and keeps the script alive for as long as the
// function exists. Replaces a function that belongs to another script. Returns EREDEFFUN if
// the same script has already declared a function with this name and EISBUILTIN if this is
// the name of a builtin command. Do not call this while a function is running.
extern int NameTable_DeclareFunction(NameTable* _Nonnull self, struct Script* _Nonnull script, struct Function* _Nonnull function);

// Declares all functions of the table 'other'. They have to be new to this table.
extern void NameTable_CopyFunctions(NameTable* _Nonnull self, const NameTable* _Nonnull other);

#endif  /* NameTable_h */
