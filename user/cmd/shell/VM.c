// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "VM.h"
#include "Script.h"
#include "Stream.h"
#include "Utilities.h"
#include "builtins/Builtins.h"
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <ext/limits.h>
#include <ext/stdio.h>
#include <serena/dir.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/process.h>

// The memory stream for captured output is not reused if it is bigger than this
#define MAX_CAPTURE_CAPACITY    4096


// The place to which commands write their output
typedef struct Output {
    FILE* _Nonnull      out;
    ft_ctx_t _Nonnull   term;
} Output;


static void VM_DestroyCapture(VM* _Nonnull self);
static void VM_DeclareCommands(VM* _Nonnull self);
static void VM_DeclareEnvironmentVariables(VM* _Nonnull self);


// Creates a VM without any variables.
static VM* _Nonnull VM_CreateCommon(void)
{
    VM* self = calloc(1, sizeof(VM));

    self->out = stdout;
    self->term = FT_DEFAULT_CTX;
    self->inFd = FD_STDIN;
    self->outFd = FD_STDOUT;
    self->errFd = FD_STDERR;
    self->nullFd = -1;
    Interrupt_Init(&self->interrupt);

    self->nameTable = NameTable_Create();
    VM_DeclareCommands(self);

    self->opStack = OpStack_Create();

    return self;
}

VM* _Nonnull VM_Create(void)
{
    VM* self = VM_CreateCommon();

    self->runStack = RunStack_Create();
    VM_DeclareEnvironmentVariables(self);

    self->environCache = EnvironCache_Create(self->runStack);

    return self;
}

static int VM_OpenDirectory(VM* _Nonnull self, const char* _Nullable path)
{
    char* buf = NULL;

    if (path == NULL) {
        buf = malloc(PATH_MAX);
        if (proc_cwd(buf, PATH_MAX) != 0) {
            const int err = errno;

            free(buf);
            return err;
        }
        path = buf;
    }

    self->wdPath = strdup(path);
    self->wd = fs_open_directory(NULL, path);
    const int err = (self->wd) ? 0 : errno;
    free(buf);

    return err;
}

int VM_CreateBackground(const VM* _Nonnull parent, VM* _Nullable * _Nonnull pOutSelf)
{
    VM* self = VM_CreateCommon();

    self->isBackground = true;
    self->isInteractive = parent->isInteractive;
    self->hasOuterInput = (parent->currentFrame) ? (parent->currentFrame->input != NULL) : parent->hasOuterInput;
    self->out = parent->out;
    self->outFd = parent->outFd;
    self->errFd = parent->errFd;

    NameTable_CopyFunctions(self->nameTable, parent->nameTable);
    self->runStack = RunStack_CreateBackground(parent->runStack);
    self->environCache = EnvironCache_Create(self->runStack);

    int err = VM_OpenDirectory(self, parent->wdPath);
    if (err == 0) {
        // Nobody should steal the key presses of the foreground command
        self->nullFd = fs_open(NULL, "/dev/null", O_RDONLY);
        self->inFd = self->nullFd;
        err = (self->nullFd >= 0) ? 0 : errno;
    }
    if (err == 0) {
        self->ownTerm = ft_ctx_create(NULL, self->out);
        self->term = self->ownTerm;
        err = (self->ownTerm) ? 0 : errno;
    }
    if (err == 0 && Interrupt_CreateMonitor(&self->interrupt) != 0) {
        err = errno;
    }

    if (err != 0) {
        VM_Destroy(self);
        self = NULL;
    }
    *pOutSelf = self;
    return err;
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

        VM_ClearException(self);

        VM_DestroyCapture(self);
        Interrupt_Deinit(&self->interrupt);

        ft_ctx_destroy(self->ownTerm);
        self->ownTerm = NULL;
        if (self->nullFd >= 0) {
            (void)fd_close(self->nullFd);
            self->nullFd = -1;
        }

        dir_close(self->wd);
        self->wd = NULL;
        free(self->wdPath);
        self->wdPath = NULL;

        self->lineReader = NULL;
        free(self);
    }
}

static void VM_DeclareCommands(VM* _Nonnull self)
{
    NameTable_DeclareName(self->nameTable, "cd", cmd_cd, false);
    NameTable_DeclareName(self->nameTable, "cls", cmd_cls, false);
    NameTable_DeclareName(self->nameTable, "count", cmd_count, true);
    NameTable_DeclareName(self->nameTable, "echo", cmd_echo, false);
    NameTable_DeclareName(self->nameTable, "exists", cmd_exists, false);
    NameTable_DeclareName(self->nameTable, "exit", cmd_exit, false);
    NameTable_DeclareName(self->nameTable, "file", cmd_file, false);
    NameTable_DeclareName(self->nameTable, "first", cmd_first, true);
    NameTable_DeclareName(self->nameTable, "glob", cmd_glob, false);
    NameTable_DeclareName(self->nameTable, "history", cmd_history, false);
    NameTable_DeclareName(self->nameTable, "id", cmd_id, false);
    NameTable_DeclareName(self->nameTable, "input", cmd_input, false);
    NameTable_DeclareName(self->nameTable, "job", cmd_job, false);
    NameTable_DeclareName(self->nameTable, "json", cmd_json, false);
    NameTable_DeclareName(self->nameTable, "lines", cmd_lines, true);
    NameTable_DeclareName(self->nameTable, "list", cmd_list, false);
    NameTable_DeclareName(self->nameTable, "load", cmd_load, false);
    NameTable_DeclareName(self->nameTable, "logout", cmd_logout, false);
    NameTable_DeclareName(self->nameTable, "popcd", cmd_popcd, false);
    NameTable_DeclareName(self->nameTable, "proc", cmd_proc, false);
    NameTable_DeclareName(self->nameTable, "pushcd", cmd_pushcd, false);
    NameTable_DeclareName(self->nameTable, "pwd", cmd_pwd, false);
    NameTable_DeclareName(self->nameTable, "save", cmd_save, true);
    NameTable_DeclareName(self->nameTable, "shutdown", cmd_shutdown, false);
    NameTable_DeclareName(self->nameTable, "uptime", cmd_uptime, false);
    NameTable_DeclareName(self->nameTable, "vars", cmd_vars, false);
    NameTable_DeclareName(self->nameTable, "wait", cmd_wait, false);

    NameTable_GetName(self->nameTable, "glob")->takesPatterns = true;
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
    VM_ClearException(self);

    self->stackLimit = stack_limit();
    self->isInteractive = isInteractive;
}

void VM_End(VM* _Nonnull self)
{
    OpStack_PopAll(self->opStack);
}

static void VM_CreateCapture(VM* _Nonnull self)
{
    FILE_Memory mem;

    memset(&mem, 0, sizeof(mem));
    mem.maximumCapacity = SSIZE_MAX;
    mem.options = _IOM_FREE_ON_CLOSE;
    // Unlocked stream ('u') because no other vcpu uses it
    self->captureOut = fopen_memory(&mem, "wu");

    if (self->captureOut) {
        self->captureTerm = ft_ctx_create(NULL, self->captureOut);
        if (self->captureTerm == NULL) {
            VM_DestroyCapture(self);
        }
    }
}

static void VM_DestroyCapture(VM* _Nonnull self)
{
    ft_ctx_destroy(self->captureTerm);
    self->captureTerm = NULL;

    if (self->captureOut) {
        fclose(self->captureOut);
        self->captureOut = NULL;
    }
}

// Redirects the output of commands to memory. Stores the place that has received
// the output so far in 'pOutSaved'.
static void VM_BeginCapture(VM* _Nonnull self, Output* _Nonnull pOutSaved)
{
    pOutSaved->out = self->out;
    pOutSaved->term = self->term;

    if (self->captureOut == NULL) {
        VM_CreateCapture(self);
    }
    else {
        rewind(self->captureOut);
    }

    if (self->captureOut) {
        self->out = self->captureOut;
        self->term = self->captureTerm;
    }
}

// Turns the captured output into the result of 'f' if it doesn't have one yet. The output
// is dropped if the command has failed.
static void VM_EndCapture(VM* _Nonnull self, Frame* _Nonnull f, bool hasFailed, const Output* _Nonnull saved)
{
    FILE* fp = self->captureOut;
    FILE_MemoryQuery mq;

    self->out = saved->out;
    self->term = saved->term;
    if (fp == NULL) {
        return;
    }

    // The stream may still hold the end of a longer output from an earlier use
    fflush(fp);
    const long len = ftell(fp);
    filemem(fp, &mq);

    if (!hasFailed && len > 0) {
        if (f->result.type == kValue_Void && f->capture == kCapture_Stream) {
            Value_InitStream(&f->result, TextStream_Create(mq.base, len));
        }
        else if (f->result.type == kValue_Void) {
            Frame_SetOutputResult(f, mq.base, len);
        }
        else {
            fwrite(mq.base, 1, len, saved->out);
        }
    }

    // Don't hold on to a lot of memory
    if (mq.capacity > MAX_CAPTURE_CAPACITY) {
        VM_DestroyCapture(self);
    }
}

int VM_Call(VM* _Nonnull self, size_t argc, bool isForcedExternal, CaptureMode capture, Value* _Nullable input)
{
    int err;
    Frame f;
    CommandCallback cb = cmd_excom;
    struct Function* function = NULL;
    bool readsInput = true;
    Output saved;
    const size_t callerCount = OpStack_GetCount(self->opStack) - (argc + 1);
    Value* namep = OpStack_GetNth(self->opStack, argc);

    assert(namep->type == kValue_String);

    f.caller = self->currentFrame;
    f.name = Value_GetCharacters(namep);
    f.args = namep + 1;
    f.argc = argc;
    f.capture = capture;
    f.input = input;
    f.isInputTaken = false;
    Value_InitVoid(&f.result);
    f.status = EXIT_SUCCESS;
    f.message = NULL;

    if (!isForcedExternal) {
        Name* np = NameTable_GetName(self->nameTable, f.name);

        if (np) {
            cb = np->cb;
            function = np->function;
            readsInput = (function) ? function->usesInput : np->readsInput;
        }
    }

    // An external command captures its output itself. A function works like a block: only
    // the output of its last expression is captured
    const bool isRedirected = (capture != kCapture_None && cb != cmd_excom && function == NULL) ? true : false;

    if (isRedirected) {
        VM_BeginCapture(self, &saved);
    }

    self->currentFrame = &f;
    if (input && !readsInput) {
        // The data would silently get lost
        Frame_SetError(&f, "does not read the input of the pipe");
        err = 0;
    }
    else if (function) {
        err = self->functionCallback(self->functionContext, &f, function);
    }
    else {
        err = cb(self, &f);
    }
    self->currentFrame = f.caller;

    if (isRedirected) {
        VM_EndCapture(self, &f, (err != 0 || f.status != EXIT_SUCCESS) ? true : false, &saved);
    }

    if (err == 0 && f.status != EXIT_SUCCESS) {
        err = ECMDFAILED;
    }
    if (err == 0 && f.result.type == kValue_Stream && capture != kCapture_Stream) {
        Value result;

        err = Stream_Collect(f.result.u.stream, &result);
        if (err == 0) {
            Value_Deinit(&f.result);
            f.result = result;
        }
    }

    // An external command fills in the exception itself. An error in the body of a function
    // already describes what has failed. The status of the frame is only set if the arguments
    // are wrong or if the function doesn't read its input
    if (err != 0 && err != ERAISED && (function == NULL || f.status != EXIT_SUCCESS)) {
        (void)VM_RaiseException(self, f.name, f.message, (f.status != EXIT_SUCCESS) ? f.status : EXIT_FAILURE, false);
    }

    OpStack_PopToCount(self->opStack, callerCount);
    if (err == 0) {
        // This can not fail since it takes the place of the name
        (void)OpStack_Push(self->opStack, &f.result);
    }
    Value_Deinit(&f.result);

    return err;
}

void VM_PrintException(VM* _Nonnull self, int err, bool isInteractive)
{
    const Exception* ex = &self->exception;

    if (ex->isReported && isInteractive) {
        return;
    }

    fflush(self->out);
    fputs("Error: ", stderr);

    if (!isInteractive && ex->line > 0) {
        fiprintf(stderr, "line %d: ", ex->line);
    }
    if (ex->command) {
        const char* sp = strrchr(ex->command, '/');

        fiprintf(stderr, (ex->isReported) ? "%s failed.\n" : "%s: ", (sp) ? sp + 1 : ex->command);
    }
    if (ex->isReported) {
        return;
    }

    fiprintf(stderr, "%s.\n", (ex->message) ? ex->message : shell_strerror(err));
}

int VM_RaiseException(VM* _Nonnull self, const char* _Nullable command, char* _Nullable message, int status, bool isReported)
{
    char* newCommand = (command) ? strdup(command) : NULL;

    VM_ClearException(self);
    self->exception.command = newCommand;
    self->exception.message = message;
    self->exception.status = status;
    self->exception.isReported = isReported;

    return ERAISED;
}

void VM_ClearException(VM* _Nonnull self)
{
    free(self->exception.command);
    free(self->exception.message);
    memset(&self->exception, 0, sizeof(self->exception));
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


void Frame_SetOutputResult(Frame* _Nonnull self, const char* _Nonnull str, size_t len)
{
    if (len > 0 && str[len - 1] == '\n') {
        len--;
    }

    Frame_SetStringResult(self, str, len);
}

bool Frame_CheckForeground(Frame* _Nonnull self, const VM* _Nonnull vm)
{
    if (vm->isBackground) {
        Frame_SetError(self, "not possible in the background");
        return false;
    }
    return true;
}

const Value* _Nullable Frame_GetSource(Frame* _Nonnull self, const Value* _Nullable arg, const char* _Nonnull missingHelp)
{
    if (arg && self->input) {
        Frame_SetError(self, "expected either an argument or the input of a pipe");
        return NULL;
    }
    if (arg == NULL && self->input == NULL) {
        Frame_SetError(self, "%s", missingHelp);
        return NULL;
    }

    return (arg) ? arg : self->input;
}

void Frame_SetError(Frame* _Nonnull self, const char* _Nonnull format, ...)
{
    char* msg = NULL;
    va_list ap;

    va_start(ap, format);
    (void)vasiprintf(&msg, format, ap);
    va_end(ap);

    if (self->message) {
        char* both = NULL;

        (void)asiprintf(&both, "%s; %s", self->message, msg);
        free(self->message);
        free(msg);
        msg = both;
    }

    self->message = msg;
    if (self->status == EXIT_SUCCESS) {
        self->status = EXIT_FAILURE;
    }
}

void Frame_SetErrno(Frame* _Nonnull self, const char* _Nullable path, int err)
{
    const char* errstr = shell_strerror(err);

    if (path && *path != '\0') {
        Frame_SetError(self, "%s: %s", path, errstr);
    }
    else {
        Frame_SetError(self, "%s", errstr);
    }
}

int VM_GetHistoryCount(VM* _Nonnull self)
{
    return (self->lineReader) ? rl_history_count(self->lineReader) : 0;
}

const char* _Nonnull VM_GetHistoryAt(VM* _Nonnull self, int idx)
{
    return (self->lineReader) ? rl_history_at(self->lineReader, idx) : "";
}
