// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include "builtins/Builtins.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <serena/process.h>


static void VM_DeclareCommands(VM* _Nonnull self);
static void VM_DeclareEnvironmentVariables(VM* _Nonnull self);


VM* _Nonnull VM_Create(rl_t _Nullable lineReader, bool isLoginShell)
{
    VM* self = calloc(1, sizeof(VM));

    self->lineReader = lineReader;
    self->isLoginShell = isLoginShell;

    self->nameTable = NameTable_Create();
    VM_DeclareCommands(self);

    self->opStack = OpStack_Create();

    self->runStack = RunStack_Create();
    VM_DeclareEnvironmentVariables(self);

    self->environCache = EnvironCache_Create(self->runStack);

    return self;
}

void VM_Destroy(VM* _Nullable self)
{
    if (self) {
        EnvironCache_Destroy(self->environCache);
        self->environCache = NULL;

        RunStack_Destroy(self->runStack);
        self->runStack = NULL;

        OpStack_Destroy(self->opStack);
        self->opStack = NULL;

        NameTable_Destroy(self->nameTable);
        self->nameTable = NULL;

        CDEntry* cde = self->cdStackTos;
        while (cde) {
            CDEntry* pe = cde->prev;

            free(cde->path);
            free(cde);
            cde = pe;
        }
        self->cdStackTos = NULL;

        free(self->failedCommand);
        self->failedCommand = NULL;

        self->lineReader = NULL;
        free(self);
    }
}

static void VM_DeclareCommands(VM* _Nonnull self)
{
    NameTable_DeclareName(self->nameTable, "cd", cmd_cd);
    NameTable_DeclareName(self->nameTable, "cls", cmd_cls);
    NameTable_DeclareName(self->nameTable, "echo", cmd_echo);
    NameTable_DeclareName(self->nameTable, "exists", cmd_exists);
    NameTable_DeclareName(self->nameTable, "exit", cmd_exit);
    NameTable_DeclareName(self->nameTable, "file", cmd_file);
    NameTable_DeclareName(self->nameTable, "history", cmd_history);
    NameTable_DeclareName(self->nameTable, "id", cmd_id);
    NameTable_DeclareName(self->nameTable, "input", cmd_input);
    NameTable_DeclareName(self->nameTable, "list", cmd_list);
    NameTable_DeclareName(self->nameTable, "load", cmd_load);
    NameTable_DeclareName(self->nameTable, "logout", cmd_logout);
    NameTable_DeclareName(self->nameTable, "popcd", cmd_popcd);
    NameTable_DeclareName(self->nameTable, "proc", cmd_proc);
    NameTable_DeclareName(self->nameTable, "pushcd", cmd_pushcd);
    NameTable_DeclareName(self->nameTable, "pwd", cmd_pwd);
    NameTable_DeclareName(self->nameTable, "save", cmd_save);
    NameTable_DeclareName(self->nameTable, "shutdown", cmd_shutdown);
    NameTable_DeclareName(self->nameTable, "uptime", cmd_uptime);
    NameTable_DeclareName(self->nameTable, "vars", cmd_vars);
    NameTable_DeclareName(self->nameTable, "wait", cmd_wait);
}

static void VM_DeclareEnvironmentVariables(VM* _Nonnull self)
{
    Value val;
    char** envp = environ;

    while (*envp) {
        char* keyp = *envp;
        char* eqp = strchr(keyp, '=');
        char* valp = (eqp) ? eqp + 1 : NULL;

        if (valp) {
            Value_InitCString(&val, valp, kValueFlag_NoCopy);

            *eqp = '\0';
            // We ignore non-fatal errors here and simply drop the erroneous
            // environment variable because we don't want the shell to die over
            // e.g. a simple redefinition...
            (void)RunStack_DeclareVariable(self->runStack, kVarModifier_Public | kVarModifier_Mutable, "global", keyp, &val);
            *eqp = '=';
        }

        envp++;
    }
}

void VM_Begin(VM* _Nonnull self, bool isInteractive)
{
    free(self->failedCommand);
    self->failedCommand = NULL;

    self->stackLimit = stack_limit();
    self->isInteractive = isInteractive;
}

void VM_End(VM* _Nonnull self)
{
    OpStack_PopAll(self->opStack);
}

int VM_Call(VM* _Nonnull self, size_t argc, bool isForcedExternal, int* _Nonnull pOutStatus)
{
    int err;
    Frame f;
    CommandCallback cb = cmd_excom;
    const size_t callerCount = OpStack_GetCount(self->opStack) - (argc + 1);
    Value* namep = OpStack_GetNth(self->opStack, argc);

    assert(namep->type == kValue_String);

    f.caller = self->currentFrame;
    f.name = Value_GetCharacters(namep);
    f.args = namep + 1;
    f.argc = argc;
    Value_InitVoid(&f.result);
    f.status = 0;
    f.argv = NULL;

    if (!isForcedExternal) {
        Name* np = NameTable_GetName(self->nameTable, f.name);

        if (np) {
            cb = np->cb;
        }
    }

    self->currentFrame = &f;
    err = cb(self, &f);
    self->currentFrame = f.caller;

    if (err != 0) {
        free(self->failedCommand);
        self->failedCommand = strdup(f.name);
    }

    free(f.argv);
    OpStack_PopToCount(self->opStack, callerCount);
    if (err == 0) {
        // This can not fail since it takes the place of the name
        (void)OpStack_Push(self->opStack, &f.result);
    }
    Value_Deinit(&f.result);

    *pOutStatus = f.status;
    return err;
}


void Frame_SetResult(Frame* _Nonnull self, const Value* _Nonnull value)
{
    Value newResult;

    // 'value' may be the current result
    Value_InitCopy(&newResult, value);
    newResult.flags &= ~kValueFlag_Word;
    Value_Deinit(&self->result);
    self->result = newResult;
}

void Frame_SetBoolResult(Frame* _Nonnull self, bool flag)
{
    Value_Deinit(&self->result);
    Value_InitBool(&self->result, flag);
}

void Frame_SetIntegerResult(Frame* _Nonnull self, int32_t i32)
{
    Value_Deinit(&self->result);
    Value_InitInteger(&self->result, i32);
}

void Frame_SetCStringResult(Frame* _Nonnull self, const char* _Nonnull str)
{
    Frame_SetStringResult(self, str, strlen(str));
}

void Frame_SetStringResult(Frame* _Nonnull self, const char* _Nonnull str, size_t len)
{
    Value_Deinit(&self->result);

    if (len > 0) {
        Value_InitString(&self->result, str, len, 0);
    }
    else {
        Value_InitEmptyString(&self->result);
    }
}

int Frame_GetArgv(Frame* _Nonnull self, char** _Nonnull * _Nonnull pOutArgv)
{
    if (self->argv == NULL) {
        self->argv = malloc(sizeof(char*) * (self->argc + 2));

        self->argv[0] = (char*)self->name;
        for (size_t i = 0; i < self->argc; i++) {
            Value_ToString(&self->args[i]);
            self->argv[i + 1] = (char*)Value_GetCharacters(&self->args[i]);
        }
        self->argv[self->argc + 1] = NULL;
    }

    *pOutArgv = self->argv;
    return (int)(self->argc + 1);
}


int VM_GetHistoryCount(VM* _Nonnull self)
{
    return (self->lineReader) ? rl_history_count(self->lineReader) : 0;
}

const char* _Nonnull VM_GetHistoryAt(VM* _Nonnull self, int idx)
{
    return (self->lineReader) ? rl_history_at(self->lineReader, idx) : "";
}
