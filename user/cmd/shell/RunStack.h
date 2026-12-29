// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef RunStack_h
#define RunStack_h

#include "Errors.h"
#include "Value.h"


enum {
    kVarModifier_Mutable = 1,
    kVarModifier_Public = 2,      // Should be included in a command's environment Values
};


typedef struct Variable {
    struct Variable* _Nullable  next;       // Next variable in hash chain
    const char* _Nonnull        name;
    uint32_t                    modifiers;
    Value                       value;
} Variable;


typedef struct Scope {
    struct Scope* _Nullable parent;
    Variable **             hashtable;
    size_t                  hashtableCapacity;
    int                     level;                      // Scope level. The first level (global scope) is 0, next inner scope is 1, etc...
    int                     publicVariablesCount;       // Number of public variable definitions in this scope
    bool                    isReadOnly;                 // Copy of a scope for a background command
} Scope;


typedef struct RunStack {
    Scope* _Nonnull     currentScope;
    Scope* _Nonnull     globalScope;
    Scope* _Nullable    scriptScope;                    // Top-level scope of a script. NULL at the prompt
    Scope* _Nullable    functionScope;                  // Outermost scope of the active function. NULL if there is none
    int                 generationOfPublicVariables;

    Scope* _Nullable    cachedScopes;                   // Threaded through scope->parent
    int                 cachedScopesCount;
} RunStack;


// What is needed to return from a function
typedef struct FunctionMark {
    Scope* _Nonnull     currentScope;
    Scope* _Nullable    functionScope;
} FunctionMark;


typedef int (*RunStackIterator)(void* _Nullable context, const Variable* _Nonnull v, int level, bool* _Nonnull pOutDone);


extern RunStack* _Nonnull RunStack_Create(void);
// Creates a stack for a background command: read-only copies of all scopes that are currently
// visible and an empty scope on top of them.
extern RunStack* _Nonnull RunStack_CreateBackground(const RunStack* _Nonnull other);
extern void RunStack_Destroy(RunStack* _Nullable self);

extern void RunStack_PushScope(RunStack* _Nonnull self);
extern int RunStack_PopScope(RunStack* _Nonnull self);

// Pushes the scope of a script. This is the scope with the name 'script'.
extern void RunStack_PushScriptScope(RunStack* _Nonnull self);

// Pushes the scope of a function. The parent of this scope is the top-level scope of the
// script or prompt. So the function doesn't see the variables of its caller.
extern void RunStack_BeginFunction(RunStack* _Nonnull self, FunctionMark* _Nonnull mark);

// Pops the scope of the function and makes the scopes of the caller visible again.
extern void RunStack_EndFunction(RunStack* _Nonnull self, const FunctionMark* _Nonnull mark);

// Marks the variable named 'name' as public or internal. Public variables are
// exported to the environment and thus are visible to child processes; internal
// variables are only visible to the shell process.
extern int RunStack_SetVariablePublic(RunStack* _Nonnull self, const char* _Nullable scope, const char* _Nonnull name, bool bPublic);

// Returns a number that represents the current generation of public variables.
// This number changes every time a new public variable is added to the current
// scope, a variable is public or no longer public or the current scope is
// popped off the scope stack and it contained public variables.
extern int RunStack_GetGenerationOfPublicVariables(RunStack* _Nonnull self);

// Informs the run stack that the value of a public variable has changed. This
// updates the generation of public variables.
extern void RunStack_DidChangePublicVariable(RunStack* _Nonnull self);

// Looks through the scopes on the run stack and returns the top-most definition
// of the variable with name 'name'. Looks in a single scope only if 'scope' is 'global' or
// 'script'. 'scope' may be "".
extern Variable* _Nullable RunStack_GetVariable(RunStack* _Nonnull self, const char* _Nullable scope, const char* _Nonnull name);

// Returns a variable that the current code may change. Returns EUNDEFVAR if it doesn't
// exist, EIMMUTABLE if it can not be changed and EOUTERVAR if a function wants to change a
// variable outside of the function without naming the scope.
extern int RunStack_GetMutableVariable(RunStack* _Nonnull self, const char* _Nullable scope, const char* _Nonnull name, Variable* _Nullable * _Nonnull pOutVar);

// Iterates all variable definitions. Note that this includes variables in a
// lower scope that are shadowed in a higher scope. The callback has to resolve
// this ambiguity itself. It may use the provided scope level to do this. That
// said, this function guarantees that variables are iterated starting in the
// current scope and moving towards the bottom scope. It also guarantees that
// all variables of a scope X are iterated before the variable of the parent
// scope X-1 are iterated. The iteration continues until the callback either
// returns with an error or it sets 'pOutDone' to true. Note that 'pOutDone' is
// initialized to false when the iterator is called.
extern int RunStack_Iterate(RunStack* _Nonnull self, RunStackIterator _Nonnull cb, void* _Nullable context);

extern int RunStack_DeclareVariable(RunStack* _Nonnull self, unsigned int modifiers, const char* _Nullable scope, const char* _Nonnull name, const Value* _Nonnull value);

#endif  /* RunStack_h */
