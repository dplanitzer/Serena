// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "FileStream.h"
#include "Stream.h"
#include "Utilities.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define SYNTAX_ERROR    "expected 'save <text> to <path>'"

typedef struct args {
    bool        isAppend;
    bool        isRaw;
    const char* text;
    const char* to;
    const char* path;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("save [-a | --append] [-r | --raw] [text] to <path>"),

    ARG_BOOL('a', "append", isAppend, "append to the end of the file"),
    ARG_BOOL('r', "raw", isRaw, "save file as a raw binary"),
    ARG_POSITIONAL_STRING(text),
    ARG_POSITIONAL_STRING(to),
    ARG_POSITIONAL_STRING(path)
);


static int do_save(VM* _Nonnull vm, const args_t* _Nonnull args, const Value* _Nonnull data, Frame* _Nonnull f)
{
    const char* path = args->path;
    TextReader reader;
    int err = 0;
    int writeErr = 0;
    // Unlocked stream ('u') because no other vcpu uses it
    char mode[4] = {'w', 'u', '\0', '\0'};

    if (args->isAppend) {
        mode[0] = 'a';
    }
    if (args->isRaw) {
        mode[2] = 'b';
    }

    if (FileStream_IsReading(vm, path)) {
        Frame_SetErrno(f, path, EFILEINUSE);
        return 0;
    }

    FILE* fp = open_file(vm->wd, path, mode);
    if (fp == NULL) {
        Frame_SetErrno(f, path, errno);
        return 0;
    }

    TextReader_Init(&reader, data, false);
    while (writeErr == 0) {
        err = TextReader_Next(&reader);
        if (err != 0 || reader.text == NULL) {
            break;
        }
        if (fwrite(reader.text, 1, reader.length, fp) != reader.length) {
            writeErr = errno;
        }
    }
    TextReader_Deinit(&reader);

    if (fclose(fp) != 0 && writeErr == 0) {
        writeErr = errno;
    }
    if (err == 0 && writeErr != 0) {
        Frame_SetErrno(f, path, writeErr);
    }

    return err;
}

// save "test" to my_file.txt
// echo "test" | save to my_file.txt
int cmd_save(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    Value text;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    if (f->input && args.path == NULL) {
        // There is no text
        args.path = args.to;
        args.to = args.text;
        args.text = NULL;
    }
    if (args.path == NULL || strcmp(args.to, "to")) {
        Frame_SetError(f, "%s", (f->input) ? "expected 'save to <path>'" : SYNTAX_ERROR);
        return 0;
    }

    if (args.text) {
        Value_InitCString(&text, args.text, kValueFlag_NoCopy);
    }
    const Value* data = Frame_GetSource(f, (args.text) ? &text : NULL, SYNTAX_ERROR);
    if (data == NULL) {
        return 0;
    }

    return do_save(vm, &args, data, f);
}
