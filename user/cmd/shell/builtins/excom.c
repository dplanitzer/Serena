// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "CommandStream.h"
#include "VM.h"
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>


static const char gSearchPath[] = "/System/Commands/";


static bool should_use_search_path(const char* _Nonnull path)
{
    // Series of dots with at least one slash
    while (*path == '.') {
        path++;
    }

    if (*path == '/') {
        return false;
    }

    return true;
}

// Returns the path of the executable for the command 'name'. The caller has to free it.
static int copy_command_path(const char* _Nonnull name, char* _Nullable * _Nonnull pOutPath)
{
    const char* searchPath = (should_use_search_path(name)) ? gSearchPath : "";
    const size_t pathLen = strlen(searchPath) + strlen(name);

    *pOutPath = NULL;
    if (pathLen > PATH_MAX - 1) {
        return ENAMETOOLONG;
    }

    char* path = malloc(pathLen + 1);
    strcpy(path, searchPath);
    strcat(path, name);

    *pOutPath = path;
    return 0;
}

// An external command receives strings only. null has no string representation that the
// command would be able to recognize. So we don't want to run e.g. 'delete $x' if $x is
// null because this would delete a file named 'null'. The word null is just text though.
static bool is_null(const Value* _Nonnull vp)
{
    return (vp->type == kValue_Void && (vp->flags & kValueFlag_Word) == 0) ? true : false;
}

static bool has_null_argument(const Frame* _Nonnull f)
{
    for (size_t i = 0; i < f->argc; i++) {
        const Value* vp = &f->args[i];
        const size_t n = (vp->type == kValue_Array) ? Value_GetCount(vp) : 0;

        if (is_null(vp)) {
            return true;
        }
        for (size_t j = 0; j < n; j++) {
            if (is_null(Value_GetElement(vp, j))) {
                return true;
            }
        }
    }

    return false;
}

// The arguments of an external command
typedef struct CommandLine {
    char** _Nonnull argv;       // NULL terminated
    Value* _Nonnull values;     // Own the strings in 'argv', except for the name of the command
    size_t          count;
} CommandLine;

static void CommandLine_Add(CommandLine* _Nonnull self, const Value* _Nonnull vp)
{
    Value* dp = &self->values[self->count++];

    Value_InitCopy(dp, vp);
    Value_ToString(dp);
    self->argv[self->count] = (char*)Value_GetCharacters(dp);
}

// Converts the arguments to strings. Every element of an array becomes an argument of its
// own. A dictionary and an array inside of an array are passed as JSON text.
static void CommandLine_Init(CommandLine* _Nonnull self, const Frame* _Nonnull f)
{
    size_t count = 0;

    for (size_t i = 0; i < f->argc; i++) {
        count += (f->args[i].type == kValue_Array) ? Value_GetCount(&f->args[i]) : 1;
    }

    self->argv = malloc(sizeof(char*) * (count + 2));
    self->values = malloc(sizeof(Value) * (count + 1));
    self->count = 0;

    self->argv[0] = (char*)f->name;
    for (size_t i = 0; i < f->argc; i++) {
        const Value* vp = &f->args[i];

        if (vp->type == kValue_Array) {
            const size_t n = Value_GetCount(vp);

            for (size_t j = 0; j < n; j++) {
                CommandLine_Add(self, Value_GetElement(vp, j));
            }
        }
        else {
            CommandLine_Add(self, vp);
        }
    }
    self->argv[count + 1] = NULL;
}

static void CommandLine_Deinit(CommandLine* _Nonnull self)
{
    for (size_t i = 0; i < self->count; i++) {
        Value_Deinit(&self->values[i]);
    }
    free(self->values);
    free(self->argv);
}

// Runs an external command. The VM calls this if there is no builtin command with the
// name of the frame. This is the only place that knows how to do this.
int cmd_excom(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char* path = NULL;
    Stream* stream;
    const bool canDetach = vm->canDetach;
    bool isDetached;

    if (has_null_argument(f)) {
        return ETYPEMISMATCH;
    }

    int err = copy_command_path(f->name, &path);
    if (err == 0) {
        CommandLine cl;

        CommandLine_Init(&cl, f);

        // The command writes to the same file or terminal. Keep the output in order
        fflush(vm->out);
        err = CommandStream_Create(vm, f->name, path, cl.argv, f->input, (f->capture != kCapture_None) ? true : false, &stream);
        CommandLine_Deinit(&cl);
    }
    free(path);

    if (err != 0) {
        return (err == ENOENT) ? ENOCMD : err;
    }

    switch (f->capture) {
        case kCapture_Stream:
            // The next command in the pipe takes care of the rest
            Value_InitStream(&f->result, stream);
            return 0;

        case kCapture_Value: {
            Value output;

            err = Stream_Collect(stream, &output);
            if (err == 0) {
                f->result = output;
            }
            break;
        }

        default:
            err = CommandStream_Run(stream, canDetach, &isDetached);
            if (isDetached) {
                // The interpreter turns it into a job
                vm->detachedStream = stream;
                return 0;
            }
            break;
    }
    Stream_Release(stream);

    return err;
}
