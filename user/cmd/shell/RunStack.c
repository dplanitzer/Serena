// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "RunStack.h"
#include "Utilities.h"
#include <string.h>
#include <ext/hash.h>

////////////////////////////////////////////////////////////////////////////////
// Variable
////////////////////////////////////////////////////////////////////////////////

static Variable* _Nonnull Variable_Create(unsigned int modifiers, const char* _Nonnull name, const Value* _Nonnull value)
{
    Variable* self = calloc(1, sizeof(Variable));

    self->name = strdup(name);
    Value_InitCopy(&self->value, value);
    self->value.flags &= ~kValueFlag_Word;
    self->modifiers = modifiers;

    return self;
}

static void Variable_Destroy(Variable* _Nullable self)
{
    if (self) {
        Value_Deinit(&self->value);

        free((char*)self->name);
        self->name = NULL;

        free(self);
    }
}


////////////////////////////////////////////////////////////////////////////////
// Scope
////////////////////////////////////////////////////////////////////////////////

#define INITIAL_HASHTABLE_CAPACITY  16

static void _Scope_DestroyHashtable(Scope* _Nonnull self);
static void Scope_UndeclareAllVariables(Scope* _Nonnull self);


static Scope* _Nonnull Scope_Create(void)
{
    Scope* self = calloc(1, sizeof(Scope));

    self->hashtable = calloc(INITIAL_HASHTABLE_CAPACITY, sizeof(Variable*));
    self->hashtableCapacity = INITIAL_HASHTABLE_CAPACITY;

    return self;
}

static void Scope_Destroy(Scope* _Nullable self)
{
    if (self) {
        _Scope_DestroyHashtable(self);
        free(self);
    }
}

static void _Scope_DestroyHashtable(Scope* _Nonnull self)
{
    Scope_UndeclareAllVariables(self);

    free(self->hashtable);
    self->hashtable = NULL;
    self->hashtableCapacity = 0;
}

static void Scope_SetParent(Scope* _Nonnull self, Scope* _Nullable parent)
{
    self->parent = parent;
    self->level = (parent) ? parent->level + 1 : 0;
}

static Variable* _Nullable _Scope_GetVariable(Scope* _Nonnull self, const char* _Nonnull name, size_t hashCode)
{
    Variable* vp = self->hashtable[hashCode % self->hashtableCapacity];

    while (vp) {
        if (!strcmp(vp->name, name)) {
            return vp;
        }

        vp = vp->next;
    }

    return NULL;
}

static Variable* _Nullable Scope_GetVariable(Scope* _Nonnull self, const char* _Nonnull name)
{
    return _Scope_GetVariable(self, name, hash_string(name));
}

static int Scope_Iterate(Scope* _Nonnull self, RunStackIterator _Nonnull cb, void* _Nullable context, bool* _Nonnull pOutDone)
{
    int err = 0;
    bool done = false;

    for (size_t i = 0; i < self->hashtableCapacity; i++) {
        Variable* vp = self->hashtable[i];

        while (vp) {
            err = cb(context, vp, self->level, &done);

            if (err != 0 || done) {
                goto out;
            }
        
            vp = vp->next;
        }
    }

out:
    *pOutDone = done;
    return err;
}

static int Scope_DeclareVariable(Scope* _Nonnull self, unsigned int modifiers, const char* _Nonnull name, const Value* value)
{
    int err = 0;
    Variable* vp;
    const size_t hashCode = hash_string(name);
    const size_t hashIndex = hashCode % self->hashtableCapacity;

    if (_Scope_GetVariable(self, name, hashCode)) {
        err = EREDEFVAR;
        goto catch;
    }

    vp = Variable_Create(modifiers, name, value);
    vp->next = self->hashtable[hashIndex];
    self->hashtable[hashIndex] = vp;

catch:
    return err;
}

// Removes all variables from the scope
static void Scope_UndeclareAllVariables(Scope* _Nonnull self)
{
    for (size_t i = 0; i < self->hashtableCapacity; i++) {
        Variable* vp = self->hashtable[i];

        while (vp) {
            Variable* next_vp = vp->next;

            Variable_Destroy(vp);
            vp = next_vp;
        }

        self->hashtable[i] = NULL;
    }

    self->publicVariablesCount = 0;
}



////////////////////////////////////////////////////////////////////////////////
// RunStack
////////////////////////////////////////////////////////////////////////////////

#define MAX_SCOPES_TO_CACHE 2


RunStack* _Nonnull RunStack_Create(void)
{
    RunStack* self = calloc(1, sizeof(RunStack));

    RunStack_PushScope(self);
    return self;
}

static Scope* _Nonnull Scope_CreateReadOnlyCopy(const Scope* _Nonnull other)
{
    Scope* self = Scope_Create();

    // The capacity is always the same
    for (size_t i = 0; i < other->hashtableCapacity; i++) {
        for (const Variable* vp = other->hashtable[i]; vp; vp = vp->next) {
            (void)Scope_DeclareVariable(self, vp->modifiers, vp->name, &vp->value);
        }
    }
    self->level = other->level;
    self->publicVariablesCount = other->publicVariablesCount;
    self->isReadOnly = true;

    return self;
}

RunStack* _Nonnull RunStack_CreateBackground(const RunStack* _Nonnull other)
{
    RunStack* self = calloc(1, sizeof(RunStack));
    Scope** pp = &self->currentScope;

    for (const Scope* scope = other->currentScope; scope; scope = scope->parent) {
        *pp = Scope_CreateReadOnlyCopy(scope);

        if (scope == other->globalScope) {
            self->globalScope = *pp;
        }
        if (scope == other->scriptScope) {
            self->scriptScope = *pp;
        }
        pp = &(*pp)->parent;
    }

    RunStack_PushScope(self);
    return self;
}

void RunStack_Destroy(RunStack* _Nullable self)
{
    if (self) {
        Scope* scope = self->currentScope;

        // Scope stack
        while (scope) {
            Scope* ns = scope->parent;

            Scope_Destroy(scope);
            scope = ns;
        }
        self->currentScope = NULL;

        // Cached scopes
        scope = self->cachedScopes;
        while (scope) {
            Scope* ns = scope->parent;

            Scope_Destroy(scope);
            scope = ns;
        }
        self->cachedScopes = NULL;

        free(self);
    }
}

void RunStack_PushScope(RunStack* _Nonnull self)
{
    Scope* scope;

    // Reuse a cached scope if possible
    if (self->cachedScopes) {
        scope = self->cachedScopes;

        self->cachedScopes = scope->parent;
        scope->parent = NULL;
        self->cachedScopesCount--;
    }
    else {
        scope = Scope_Create();
    }


    // Push the scope on the scope stack
    Scope_SetParent(scope, self->currentScope);

    if (self->currentScope == NULL) {
        self->globalScope = scope;
    }
    self->currentScope = scope;
}

int RunStack_PopScope(RunStack* _Nonnull self)
{
    if (self->currentScope->parent == NULL) {
        return EUNDERFLOW;
    }

    if (self->currentScope->publicVariablesCount > 0) {
        self->generationOfPublicVariables++;
    }


    // Pop the scope from the scope stack
    Scope* scope = self->currentScope;
    if (scope == self->scriptScope) {
        self->scriptScope = NULL;
    }
    else if (scope == self->globalScope) {
        self->globalScope = NULL;
    }
    self->currentScope = scope->parent;
    Scope_SetParent(scope, NULL);


    // Cache the scope if possible
    if (self->cachedScopesCount < MAX_SCOPES_TO_CACHE) {
        Scope_UndeclareAllVariables(scope);

        scope->parent = self->cachedScopes;
        self->cachedScopes = scope;
        self->cachedScopesCount++;
    }
    else {
        Scope_Destroy(scope);
    }

    return 0;
}

void RunStack_PushScriptScope(RunStack* _Nonnull self)
{
    RunStack_PushScope(self);
    self->scriptScope = self->currentScope;
}

// Public variables in the scopes of the caller are not visible to the function and the
// commands that it runs.
static void _RunStack_DidHideScopes(RunStack* _Nonnull self, const Scope* _Nonnull scope, const Scope* _Nonnull topScope)
{
    while (scope != topScope && scope) {
        if (scope->publicVariablesCount > 0) {
            self->generationOfPublicVariables++;
            break;
        }
        scope = scope->parent;
    }
}

void RunStack_BeginFunction(RunStack* _Nonnull self, FunctionMark* _Nonnull mark)
{
    Scope* topScope = (self->scriptScope) ? self->scriptScope : self->globalScope;

    mark->currentScope = self->currentScope;
    mark->functionScope = self->functionScope;

    _RunStack_DidHideScopes(self, self->currentScope, topScope);
    self->currentScope = topScope;
    RunStack_PushScope(self);
    self->functionScope = self->currentScope;
}

void RunStack_EndFunction(RunStack* _Nonnull self, const FunctionMark* _Nonnull mark)
{
    Scope* topScope = (self->scriptScope) ? self->scriptScope : self->globalScope;

    RunStack_PopScope(self);
    self->currentScope = mark->currentScope;
    self->functionScope = mark->functionScope;
    _RunStack_DidHideScopes(self, self->currentScope, topScope);
}

static Scope* _Nullable _RunStack_GetScopeForName(RunStack* _Nonnull self, const char* _Nullable scopeName)
{
    Scope* scope = self->currentScope;

    if (scopeName && *scopeName != '\0') {
        if (!strcmp(scopeName, "global")) {
            scope = self->globalScope;
        }
        else if (!strcmp(scopeName, "script")) {
            scope = self->scriptScope;
        }
        else {
            scope = NULL;
        }
    }
    return scope;
}

static Variable* _Nullable _RunStack_GetVariable(RunStack* _Nonnull self, const char* _Nullable scopeName, const char* _Nonnull name, Scope* _Nonnull * _Nullable pOutScope)
{
    const size_t hashCode = hash_string(name);
    Scope* scope = _RunStack_GetScopeForName(self, scopeName);
    Variable* vp = NULL;

    while (scope) {
        vp = _Scope_GetVariable(scope, name, hashCode);
        if (vp) {
            break;
        }

        // A named scope doesn't include its parents
        scope = (scopeName && *scopeName != '\0') ? NULL : scope->parent;
    }

    if (pOutScope) {
        *pOutScope = (vp) ? scope : NULL;
    }

    return vp;
}

int RunStack_SetVariablePublic(RunStack* _Nonnull self, const char* _Nullable scopeName, const char* _Nonnull name, bool bPublic)
{
    Scope* scope;
    Variable* vp = _RunStack_GetVariable(self, scopeName, name, &scope);

    if (vp == NULL) {
        return (scope) ? EUNDEFVAR : ENOSCOPE;
    }

    if (bPublic && (vp->modifiers & kVarModifier_Public) == 0) {
        vp->modifiers |= kVarModifier_Public;
        scope->publicVariablesCount++;
        self->generationOfPublicVariables++;
    }
    else if (!bPublic && (vp->modifiers & kVarModifier_Public) == kVarModifier_Public) {
        vp->modifiers &= ~kVarModifier_Public;
        scope->publicVariablesCount--;
        self->generationOfPublicVariables++;
    }

    return 0;
}

int RunStack_GetGenerationOfPublicVariables(RunStack* _Nonnull self)
{
    return self->generationOfPublicVariables;
}

void RunStack_DidChangePublicVariable(RunStack* _Nonnull self)
{
    self->generationOfPublicVariables++;
}

Variable* _Nullable RunStack_GetVariable(RunStack* _Nonnull self, const char* _Nullable scopeName, const char* _Nonnull name)
{
    return _RunStack_GetVariable(self, scopeName, name, NULL);
}

int RunStack_GetMutableVariable(RunStack* _Nonnull self, const char* _Nullable scopeName, const char* _Nonnull name, Variable* _Nullable * _Nonnull pOutVar)
{
    Scope* scope;
    Variable* vp = _RunStack_GetVariable(self, scopeName, name, &scope);

    *pOutVar = vp;
    if (vp == NULL) {
        return EUNDEFVAR;
    }
    if ((vp->modifiers & kVarModifier_Mutable) == 0) {
        return EIMMUTABLE;
    }
    if (scope->isReadOnly) {
        return EBKGVAR;
    }
    if (self->functionScope && scope->level < self->functionScope->level && (scopeName == NULL || *scopeName == '\0')) {
        return EOUTERVAR;
    }

    return 0;
}

int RunStack_Iterate(RunStack* _Nonnull self, RunStackIterator _Nonnull cb, void* _Nullable context)
{
    int err = 0;
    bool done = false;
    Scope* scope = self->currentScope;

    while (scope) {
        err = Scope_Iterate(scope, cb, context, &done);

        if (err != 0 || done) {
            break;
        }

        scope = scope->parent;
    }

    return err;
}

int RunStack_DeclareVariable(RunStack* _Nonnull self, unsigned int modifiers, const char* _Nullable scopeName, const char* _Nonnull name, const Value* _Nonnull value)
{
    int err = 0;
    Scope* scope = _RunStack_GetScopeForName(self, scopeName);

    if (scope == NULL) {
        return ENOSCOPE;
    }
    if (scope->isReadOnly) {
        return EBKGVAR;
    }

    err = Scope_DeclareVariable(scope, modifiers, name, value);
    if (err == 0 && (modifiers & kVarModifier_Public) == kVarModifier_Public) {
        scope->publicVariablesCount++;
        self->generationOfPublicVariables++;
    }

    return err;
}
